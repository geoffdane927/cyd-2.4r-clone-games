#include <Arduino.h>
#include <SPI.h>
#include <SD.h>
#include <FS.h>
#include <Preferences.h>
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <Bluepad32.h>
#include <math.h>
#include <string.h>

static constexpr int SCREEN_W=320, SCREEN_H=240;
static constexpr int TOUCH_CS=33, TOUCH_IRQ=36, SD_CS=5;
static constexpr int SD_SCK=18, SD_MISO=19, SD_MOSI=23;
static constexpr int MAP_W=128, MAP_H=128, MAP_BYTES=MAP_W*MAP_H;
static constexpr int HORIZON=68;
static constexpr uint16_t SKY=0x5D3F, GRASS_A=0x2645, GRASS_B=0x2E86;
static constexpr uint16_t ROAD=0x7BEF, ROAD_DARK=0x632C, CURB_RED=0xF800, CURB_WHITE=0xFFFF;

TFT_eSPI tft;
XPT2046_Touchscreen touch(TOUCH_CS,TOUCH_IRQ);
SPIClass sdSPI(HSPI);
Preferences prefs;
static ControllerPtr controller=nullptr;
static uint8_t track[MAP_BYTES];
static uint16_t editorPixels[MAP_BYTES];
static bool sdReady=false, calibrated=false;
static bool touchWasDown=false;
static bool trackDirty=false;
static float calA=0,calB=0,calC=0,calD=0,calE=0,calF=0;
static float carX=64.0f, carY=94.0f, heading=0.0f, speed=0.0f;
static uint32_t lastFrame=0;
static bool running=true;

static void onConnectedController(ControllerPtr ctl) { controller=ctl; }
static void onDisconnectedController(ControllerPtr ctl) { if(controller==ctl) controller=nullptr; }

static bool controllerConnected() { return controller && controller->isConnected(); }
static void updateController() { BP32.update(); }

static bool rawTouch(int &x,int &y,bool &down) {
    down=touch.touched();
    if(!down) return false;
    TS_Point p=touch.getPoint();
    if(calibrated) {
        x=(int)(calA*p.x+calB*p.y+calC);
        y=(int)(calD*p.x+calE*p.y+calF);
    } else {
        x=map(p.y,370,3825,0,SCREEN_W);
        y=map(p.x,330,3700,SCREEN_H,0);
    }
    x=constrain(x,0,SCREEN_W-1);
    y=constrain(y,0,SCREEN_H-1);
    return true;
}

static bool touchTap(int &x,int &y) {
    bool down=false;
    rawTouch(x,y,down);
    bool tapped=down && !touchWasDown;
    touchWasDown=down;
    return tapped;
}

static void waitTouchRelease() {
    while(touch.touched()) delay(8);
    touchWasDown=false;
}

static bool solve3(float m[3][4],float out[3]) {
    for(int i=0;i<3;i++) {
        int pivot=i;
        for(int r=i+1;r<3;r++) if(fabsf(m[r][i])>fabsf(m[pivot][i])) pivot=r;
        if(fabsf(m[pivot][i])<0.00001f) return false;
        if(pivot!=i) for(int c=i;c<4;c++){float v=m[i][c];m[i][c]=m[pivot][c];m[pivot][c]=v;}
        float div=m[i][i];
        for(int c=i;c<4;c++) m[i][c]/=div;
        for(int r=0;r<3;r++) if(r!=i){float q=m[r][i];for(int c=i;c<4;c++)m[r][c]-=q*m[i][c];}
    }
    for(int i=0;i<3;i++) out[i]=m[i][3];
    return true;
}

static bool calibrateTouch() {
    const int tx[4]={20,300,20,300}, ty[4]={42,42,218,218};
    int rx[4],ry[4];
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE,TFT_BLACK);
    tft.drawCentreString("TOUCH CALIBRATION",160,12,2);
    tft.drawCentreString("Tap each target",160,34,2);
    for(int i=0;i<4;i++) {
        tft.fillRect(0,82,320,28,TFT_BLACK);
        tft.drawCentreString("Target "+String(i+1)+" of 4",160,88,2);
        tft.drawCircle(tx[i],ty[i],10,TFT_YELLOW);
        tft.drawFastHLine(tx[i]-16,ty[i],32,TFT_YELLOW);
        tft.drawFastVLine(tx[i],ty[i]-16,32,TFT_YELLOW);
        uint32_t start=millis();
        while(!touch.touched()) { if(millis()-start>30000) return false; delay(8); }
        int32_t sx=0,sy=0,n=0;
        while(touch.touched() && n<32) { TS_Point p=touch.getPoint();sx+=p.x;sy+=p.y;n++;delay(5); }
        while(touch.touched()) delay(5);
        if(!n) return false;
        rx[i]=sx/n; ry[i]=sy/n;
        tft.fillCircle(tx[i],ty[i],8,TFT_GREEN);
        delay(160);
    }
    float mx[3][4]={{(float)rx[0],(float)ry[0],1,(float)tx[0]},
                    {(float)rx[1],(float)ry[1],1,(float)tx[1]},
                    {(float)rx[2],(float)ry[2],1,(float)tx[2]}};
    float my[3][4]={{(float)rx[0],(float)ry[0],1,(float)ty[0]},
                    {(float)rx[1],(float)ry[1],1,(float)ty[1]},
                    {(float)rx[2],(float)ry[2],1,(float)ty[2]}};
    float a[3],b[3];
    if(!solve3(mx,a)||!solve3(my,b)) return false;
    calA=a[0];calB=a[1];calC=a[2];calD=b[0];calE=b[1];calF=b[2];
    prefs.begin("m7os",false);
    prefs.putFloat("a",calA);prefs.putFloat("b",calB);prefs.putFloat("c",calC);
    prefs.putFloat("d",calD);prefs.putFloat("e",calE);prefs.putFloat("f",calF);
    prefs.putBool("cal",true);
    prefs.end();
    calibrated=true;
    return true;
}

static void loadCalibration() {
    prefs.begin("m7os",true);
    calibrated=prefs.getBool("cal",false);
    if(calibrated) {
        calA=prefs.getFloat("a",0);calB=prefs.getFloat("b",0);calC=prefs.getFloat("c",0);
        calD=prefs.getFloat("d",0);calE=prefs.getFloat("e",0);calF=prefs.getFloat("f",0);
    }
    prefs.end();
}

static void drawHeader(const char *right) {
    tft.fillRect(0,0,320,28,0x0010);
    tft.setTextColor(TFT_WHITE,0x0010);
    tft.drawString("MODE 7 RACER",7,7,2);
    tft.setTextColor(0x7DFF,0x0010);
    tft.drawRightString(right,312,7,2);
}

static void generateDefaultTrack() {
    memset(track,0,sizeof(track));
    for(int y=0;y<MAP_H;y++) for(int x=0;x<MAP_W;x++) {
        float dx=(x-64.0f)/42.0f;
        float dy=(y-64.0f)/30.0f;
        float d=sqrtf(dx*dx+dy*dy);
        if(d>0.78f && d<1.18f) track[y*MAP_W+x]=1;
    }
    trackDirty=true;
}

static bool saveTrack() {
    if(!sdReady) return false;
    if(!SD.exists("/DATA")) SD.mkdir("/DATA");
    if(SD.exists("/DATA/RACER.TRK")) SD.remove("/DATA/RACER.TRK");
    File f=SD.open("/DATA/RACER.TRK",FILE_WRITE);
    if(!f) return false;
    const uint8_t header[8]={'M','7','T','R',1,0,128,128};
    bool ok=f.write(header,sizeof(header))==sizeof(header) && f.write(track,sizeof(track))==sizeof(track);
    f.flush();f.close();
    if(ok) trackDirty=false;
    return ok;
}

static bool loadTrack() {
    if(!sdReady || !SD.exists("/DATA/RACER.TRK")) return false;
    File f=SD.open("/DATA/RACER.TRK",FILE_READ);
    if(!f) return false;
    uint8_t h[8];
    bool ok=f.read(h,sizeof(h))==sizeof(h) && memcmp(h,"M7TR",4)==0 &&
            h[4]==1 && h[6]==128 && h[7]==128 && f.read(track,sizeof(track))==sizeof(track);
    f.close();
    if(ok) trackDirty=false;
    return ok;
}

static inline int wrapMap(int v) { return v & 127; }

static void makeEditorPixels() {
    for(int i=0;i<MAP_BYTES;i++) editorPixels[i]=track[i]?ROAD:GRASS_A;
}

static void drawHome() {
    tft.fillScreen(0x1082);
    tft.fillRect(0,0,320,30,0x0010);
    tft.setTextColor(TFT_WHITE,0x0010);
    tft.drawCentreString("MODE 7 RACER",160,7,2);
    tft.setTextColor(0xFFFF,0x1082);
    tft.drawCentreString("A tiny pseudo-3D driving game",160,42,2);
    tft.fillRoundRect(34,76,252,42,8,0x03EF);
    tft.fillRoundRect(34,128,252,42,8,0x780F);
    tft.fillRoundRect(34,180,252,42,8,0x4208);
    tft.setTextColor(TFT_WHITE,0x03EF);tft.drawCentreString("DRIVE",160,89,2);
    tft.setTextColor(TFT_WHITE,0x780F);tft.drawCentreString("TRACK EDITOR",160,141,2);
    tft.setTextColor(TFT_WHITE,0x4208);tft.drawCentreString("SETTINGS / PAIR",160,193,2);
    tft.setTextColor(controllerConnected()?TFT_GREEN:TFT_YELLOW,0x1082);
    tft.drawCentreString(controllerConnected()?"XBOX CONTROLLER CONNECTED":"PAIR XBOX CONTROLLER",160,226,1);
}

static void drawSettings() {
    tft.fillScreen(0x1082);drawHeader("SETTINGS");
    tft.setTextColor(TFT_WHITE,0x1082);
    tft.drawString("Bluetooth gamepad",12,48,2);
    tft.setTextColor(controllerConnected()?TFT_GREEN:TFT_YELLOW,0x1082);
    tft.drawString(controllerConnected()?"Controller connected":"Hold Xbox Pair button",12,72,2);
    tft.fillRoundRect(12,112,296,36,6,0x03EF);
    tft.setTextColor(TFT_WHITE,0x03EF);tft.drawCentreString("CALIBRATE TOUCH",160,122,2);
    tft.fillRoundRect(12,158,296,36,6,0x4208);
    tft.setTextColor(TFT_WHITE,0x4208);tft.drawCentreString("BACK TO MENU",160,168,2);
    tft.setTextColor(0xBDF7,0x1082);
    tft.drawCentreString(sdReady?"SD CARD READY":"SD CARD NOT FOUND",160,212,1);
}

static void drawThickLine(int x0,int y0,int x1,int y1,int radius) {
    int dx=abs(x1-x0),sx=x0<x1?1:-1,dy=-abs(y1-y0),sy=y0<y1?1:-1,err=dx+dy;
    for(;;) {
        for(int oy=-radius;oy<=radius;oy++) for(int ox=-radius;ox<=radius;ox++)
            if(ox*ox+oy*oy<=radius*radius+1) {
                int x=x0+ox,y=y0+oy;
                if(x>=0&&x<MAP_W&&y>=0&&y<MAP_H) track[y*MAP_W+x]=1;
            }
        if(x0==x1&&y0==y1) break;
        int e2=2*err;
        if(e2>=dy){err+=dy;x0+=sx;}
        if(e2<=dx){err+=dx;y0+=sy;}
    }
    trackDirty=true;
}

static void drawEditor() {
    tft.fillScreen(0x1082);drawHeader("TRACK EDITOR");
    tft.fillRoundRect(5,42,78,34,5,0x780F);
    tft.fillRoundRect(5,84,78,34,5,0x4208);
    tft.fillRoundRect(5,126,78,34,5,0x03EF);
    tft.fillRoundRect(5,168,78,34,5,0x0010);
    tft.setTextColor(TFT_WHITE,0x780F);tft.drawCentreString("CLEAR",44,52,2);
    tft.setTextColor(TFT_WHITE,0x4208);tft.drawCentreString("SAVE",44,94,2);
    tft.setTextColor(TFT_WHITE,0x03EF);tft.drawCentreString("MENU",44,136,2);
    tft.setTextColor(TFT_WHITE,0x0010);tft.drawCentreString("PEN +",44,178,2);
    makeEditorPixels();
    tft.drawRect(94,39,132,132,TFT_WHITE);
    tft.pushImage(96,41,128,128,editorPixels);
    tft.setTextColor(TFT_WHITE,0x1082);
    tft.drawCentreString(trackDirty?"UNSAVED TRACK":"TRACK SAVED",160,190,1);
    tft.drawCentreString("Draw directly on the map to make roads",160,210,1);
    tft.drawCentreString("Thick strokes are driveable road",160,226,1);
}

static void renderWorld() {
    tft.fillRect(0,0,320,HORIZON,SKY);
    tft.fillCircle(270,43,12,0xFFE0);
    tft.fillTriangle(0,68,70,42,132,68,0x3D0B);
    tft.fillTriangle(110,68,205,38,320,68,0x34C8);
    float sn=sinf(heading),cs=cosf(heading);
    uint16_t scan[SCREEN_W];
    for(int y=HORIZON;y<SCREEN_H;y++) {
        float depth=260.0f/(float)(y-HORIZON+1);
        float sideStep=depth/110.0f;
        float wx=carX+sn*depth-cs*160.0f*sideStep;
        float wy=carY-cs*depth-sn*160.0f*sideStep;
        float stepX=cs*sideStep,stepY=sn*sideStep;
        for(int x=0;x<SCREEN_W;x++) {
            int mx=wrapMap((int)floorf(wx));
            int my=wrapMap((int)floorf(wy));
            bool road=track[my*MAP_W+mx]!=0;
            if(road) {
                bool edge=!track[my*MAP_W+wrapMap(mx-1)] || !track[my*MAP_W+wrapMap(mx+1)] ||
                          !track[wrapMap(my-1)*MAP_W+mx] || !track[wrapMap(my+1)*MAP_W+mx];
                if(edge) scan[x]=(((mx+my)&4)?CURB_RED:CURB_WHITE);
                else if(((mx+my*3)&15)<2) scan[x]=0xD69A;
                else scan[x]=(((mx^my)&2)?ROAD:ROAD_DARK);
            } else {
                scan[x]=(((mx>>2)^(my>>2))&1)?GRASS_A:GRASS_B;
            }
            wx+=stepX;wy+=stepY;
        }
        tft.pushImage(0,y,SCREEN_W,1,scan);
    }
    // Simple rear-view car sprite.
    tft.fillRoundRect(126,196,68,35,9,0xF800);
    tft.fillRoundRect(137,187,46,22,6,0xBDF7);
    tft.fillRect(121,203,8,20,TFT_BLACK);tft.fillRect(191,203,8,20,TFT_BLACK);
    tft.fillRect(134,224,13,5,TFT_YELLOW);tft.fillRect(173,224,13,5,TFT_YELLOW);
}

static void drawGameHud() {
    tft.fillRect(0,0,320,28,0x0010);
    tft.setTextColor(TFT_WHITE,0x0010);tft.drawString("MENU",8,7,2);
    tft.setTextColor(0x7DFF,0x0010);tft.drawRightString(String((int)speed)+" km/h",310,7,2);
    tft.fillRoundRect(4,190,58,44,5,0x4208);
    tft.fillRoundRect(68,190,58,44,5,0x4208);
    tft.fillRoundRect(194,190,58,44,5,0x780F);
    tft.fillRoundRect(258,190,58,44,5,0x03EF);
    tft.setTextColor(TFT_WHITE,0x4208);tft.drawCentreString("<",33,202,4);tft.drawCentreString(">",97,202,4);
    tft.setTextColor(TFT_WHITE,0x780F);tft.drawCentreString("BRAKE",223,205,1);
    tft.setTextColor(TFT_WHITE,0x03EF);tft.drawCentreString("GAS",287,205,2);
}

static bool playerOnRoad() {
    int x=wrapMap((int)carX),y=wrapMap((int)carY);
    return track[y*MAP_W+x]!=0;
}

static void resetCar() { carX=64.0f;carY=94.0f;heading=0.0f;speed=0.0f; }

static void driveFrame() {
    updateController();
    int tx=0,ty=0;bool down=false;rawTouch(tx,ty,down);
    float steer=0,throttle=0,brake=0;
    bool backTap=false;
    if(controllerConnected()) {
        steer=controller->axisX()/512.0f;
        throttle=controller->throttle()/1023.0f;
        brake=controller->brake()/1023.0f;
        backTap=controller->miscStart();
    }
    if(down) {
        if(ty<28&&tx<58) backTap=true;
        else if(ty>188) {
            if(tx<64) steer=-1;
            else if(tx<130) steer=1;
            else if(tx>255) throttle=1;
            else if(tx>190) brake=1;
        }
    }
    if(backTap) return;
    uint32_t now=millis();
    float dt=(now-lastFrame)/1000.0f;
    if(dt>0.06f)dt=0.06f;
    lastFrame=now;
    if(throttle>0.05f) speed+=82.0f*throttle*dt;
    else speed-=12.0f*dt;
    if(brake>0.05f) speed-=130.0f*brake*dt;
    speed=constrain(speed,0.0f,150.0f);
    float grip=playerOnRoad()?1.0f:0.48f;
    heading+=steer*speed*0.00042f*grip;
    carX+=sinf(heading)*speed*0.0018f + steer*speed*0.00055f;
    carY-=cosf(heading)*speed*0.0018f;
    carX=fmodf(carX+128.0f,128.0f);carY=fmodf(carY+128.0f,128.0f);
    if(!playerOnRoad()) speed*=0.985f;
    renderWorld();
    drawGameHud();
}

static void runGame() {
    waitTouchRelease();
    resetCar();lastFrame=millis();touchWasDown=false;
    while(running) {
        driveFrame();
        bool down=false;int x=0,y=0;rawTouch(x,y,down);
        bool start=controllerConnected()&&controller->miscStart();
        if((down&&x<58&&y<28)||start) break;
        delay(18);
    }
    drawHome();
}

static void runEditor() {
    waitTouchRelease();
    touchWasDown=false;
    int lastX=-1,lastY=-1;
    drawEditor();
    while(running) {
        updateController();
        int x=0,y=0;bool down=false;rawTouch(x,y,down);
        if(down) {
            if(x>=96&&x<224&&y>=41&&y<169) {
                int mx=x-96,my=y-41;
                if(lastX>=0) drawThickLine(lastX,lastY,mx,my,3);
                else drawThickLine(mx,my,mx,my,3);
                lastX=mx;lastY=my;
                // Update only the map preview while drawing.
                makeEditorPixels();
                tft.pushImage(96,41,128,128,editorPixels);
                tft.drawRect(94,39,132,132,TFT_WHITE);
            } else if(!touchWasDown) {
                lastX=lastY=-1;
                if(x<88&&y>=42&&y<78) { generateDefaultTrack();drawEditor(); }
                else if(x<88&&y>=84&&y<120) { if(saveTrack()) {drawEditor();} else {tft.setTextColor(TFT_RED,0x1082);tft.drawCentreString("SD SAVE FAILED",160,228,1);} }
                else if(x<88&&y>=126&&y<162) break;
            }
        } else { lastX=lastY=-1; }
        touchWasDown=down;
        if(controllerConnected()&&controller->miscStart()) break;
        delay(12);
    }
    drawHome();
}

static void runSettings() {
    BP32.enableNewBluetoothConnections(true);
    drawSettings();
    while(running) {
        updateController();
        int x=0,y=0;
        if(touchTap(x,y)) {
            if(y>=112&&y<150) {
                waitTouchRelease();
                calibrateTouch();
                drawSettings();
            } else if(y>=158&&y<198) {
                drawHome();
                return;
            }
        }
        if(controllerConnected()&&controller->miscStart()) {
            drawHome();
            return;
        }
        delay(12);
    }
}

static void homeLoop() {
    drawHome();
    while(running) {
        updateController();
        int x=0,y=0;
        bool tapped=touchTap(x,y);
        if(tapped) {
            if(y>=76&&y<120) { runGame(); }
            else if(y>=128&&y<170) { runEditor(); }
            else if(y>=180&&y<225) { runSettings(); }
        }
        if(controllerConnected()) {
            if(controller->a()) {
                runGame();
                while(controllerConnected()&&controller->a()) { updateController(); delay(8); }
            } else if(controller->b()) {
                runEditor();
                while(controllerConnected()&&controller->b()) { updateController(); delay(8); }
            } else if(controller->x()) {
                runSettings();
                while(controllerConnected()&&controller->x()) { updateController(); delay(8); }
            }
        }
        delay(12);
    }
}

void setup() {
    Serial.begin(115200);
    Serial.setTimeout(50);
    SPI.begin(14,12,13,15);
    tft.init();
    tft.setRotation(1);
    tft.fillScreen(TFT_BLACK);
    pinMode(27,OUTPUT);digitalWrite(27,HIGH);
    touch.begin(SPI);
    touch.setRotation(1);
    loadCalibration();

    BP32.setup(&onConnectedController,&onDisconnectedController,true);
    BP32.enableNewBluetoothConnections(true);

    sdSPI.begin(SD_SCK,SD_MISO,SD_MOSI,SD_CS);
    sdReady=SD.begin(SD_CS,sdSPI,16000000);
    if(!loadTrack()) generateDefaultTrack();

    if(!calibrated) {
        tft.fillScreen(0x1082);
        tft.setTextColor(TFT_WHITE,0x1082);
        tft.drawCentreString("MODE 7 RACER",160,55,4);
        tft.drawCentreString("Tap to calibrate, or continue",160,112,2);
        tft.drawCentreString("with default touch mapping",160,136,2);
        tft.fillRoundRect(28,180,124,36,6,0x03EF);
        tft.fillRoundRect(168,180,124,36,6,0x4208);
        tft.setTextColor(TFT_WHITE,0x03EF);tft.drawCentreString("CALIBRATE",90,191,2);
        tft.setTextColor(TFT_WHITE,0x4208);tft.drawCentreString("CONTINUE",230,191,2);
        uint32_t until=millis()+12000;
        while(millis()<until) {
            updateController();
            int x=0,y=0;
            if(touchTap(x,y)) {
                if(y>=170&&x<160) { waitTouchRelease(); calibrateTouch(); }
                break;
            }
            if(controllerConnected()&&controller->a()) break;
            delay(10);
        }
    }
    drawHome();
}

void loop() {
    homeLoop();
    delay(1);
}
