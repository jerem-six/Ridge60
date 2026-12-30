// Linux integration test only. Creates two temporary evdev gamepads.
#include <linux/uinput.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
static int device=-1;
static void require(int rc){
 if(rc<0){perror("virtual pad");exit(1);}
}
static void emit(int type,int code,int value){
 input_event event{};
 event.type=type;event.code=code;event.value=value;
 require(write(device,&event,sizeof(event)));
}
static void press(int key){
 emit(EV_KEY,key,1);emit(EV_SYN,SYN_REPORT,0);
 usleep(220000);
 emit(EV_KEY,key,0);emit(EV_SYN,SYN_REPORT,0);
 usleep(300000);
}
static void attach(){
 device=open("/dev/uinput",O_WRONLY|O_NONBLOCK);
 require(device);
 require(ioctl(device,UI_SET_EVBIT,EV_KEY));
 for(int k:{BTN_SOUTH,BTN_EAST,BTN_START,BTN_SELECT,BTN_DPAD_LEFT,BTN_DPAD_RIGHT})
   require(ioctl(device,UI_SET_KEYBIT,k));
 require(ioctl(device,UI_SET_EVBIT,EV_ABS));
 uinput_user_dev pad{};
 snprintf(pad.name,sizeof(pad.name),"Ridge60 Virtual Test Pad");
 pad.id.bustype=BUS_VIRTUAL;pad.id.vendor=0x1234;pad.id.product=0x4410;
 for(int a:{ABS_X,ABS_Y,ABS_RZ,ABS_Z}){
   require(ioctl(device,UI_SET_ABSBIT,a));
   pad.absmin[a]=(a==ABS_X||a==ABS_Y)?-32767:0;
   pad.absmax[a]=32767;
 }
 require(write(device,&pad,sizeof(pad)));
 require(ioctl(device,UI_DEV_CREATE));
 sleep(3);
}
static void detach(){
 require(ioctl(device,UI_DEV_DESTROY));close(device);
}
int main(){
 attach();
 press(BTN_DPAD_LEFT);press(BTN_SOUTH);
 sleep(15);
 press(BTN_START);
 sleep(2);
 detach();
 sleep(2);
 attach();
 press(BTN_SOUTH);
 sleep(2);
 emit(EV_KEY,BTN_START,1);emit(EV_KEY,BTN_SELECT,1);emit(EV_SYN,SYN_REPORT,0);
 usleep(350000);
 emit(EV_KEY,BTN_START,0);emit(EV_KEY,BTN_SELECT,0);emit(EV_SYN,SYN_REPORT,0);
 sleep(4);
 press(BTN_EAST);
 detach();
}
