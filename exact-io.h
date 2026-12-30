#include <linux/input.h>
#include <algorithm>
#include <cerrno>
#include <cmath>
#include <atomic>
struct Sound {
 void *pcm=nullptr;
 long (*writei)(void*,const void*,unsigned long);
 int (*recover)(void*,int,int),(*closepcm)(void*),(*drain)(void*),(*delay)(void*,long*);
 std::atomic<long> sent{0},xruns{0},errors{0},silence{0},stretch{0};
 long peak=0;
 std::thread worker;
 std::mutex lock;
 std::condition_variable ready;
 int16_t fifo[8192][2]={};
 unsigned head=0,count=0;
 bool done=false,exact=false;
 void measure(){
   std::lock_guard<std::mutex> g(lock);
   exact=true;xruns=sent=peak=0;silence=stretch=0;
   printf("Original PCM during timed drive | carry %u\n",count);
 }
 bool init(){
   void* lib=dlopen("libasound.so.2",RTLD_NOW);
   if(!lib)return false;
   int (*openpcm)(void**,const char*,int,int);
   int (*params)(void*,int,int,unsigned,unsigned,int,unsigned);
#define ALSA(f,n) f=reinterpret_cast<decltype(f)>(dlsym(lib,"snd_pcm_" #n));if(!f)return false
   ALSA(openpcm,open); ALSA(params,set_params); ALSA(writei,writei); ALSA(recover,recover);
   ALSA(closepcm,close); ALSA(drain,drain); ALSA(delay,delay);
#undef ALSA
   const char* name=getenv("RIDGE_PCM");if(!name)name="plughw:CARD=HDMI,DEV=0";
   printf("PCM %s stereo S16_LE 44100\n",name);
   // ALSA playback, S16_LE and RW_INTERLEAVED
   if(openpcm(&pcm,name,0,0)<0||params(pcm,2,3,2,44100,1,60000)<0)return false;
   worker=std::thread([this]{pump();}); return true;
 }
 size_t push(const int16_t*d,size_t n){
   if(!pcm)return n;
   samples+=n;
   for(size_t i=0;i<2*n;i++)peak=std::max(peak,labs(d[i]));
   std::unique_lock<std::mutex> g(lock);
   for(size_t j=0;j<n;j++){
     if(count>=7200)ready.wait(g,[&]{return count<7200||errors||done;});
     if(errors||done)return n;
     memcpy(fifo[(head+count++)%8192],d+2*j,4);
     if(count==3200||(exact&&count==441))ready.notify_all();
   }
   return n;
 }
 void pump(){
   std::unique_lock<std::mutex> g(lock);
   ready.wait(g,[&]{return count>=3200||done;});
   while(!done||count){
     int16_t d[882]={};
     if(exact&&!done&&count<441){
       long left=0;
       if(delay(pcm,&left)<0)left=0;
       auto us=std::clamp((left-441)*1000000L/44100,0L,26000L);
       ready.wait_for(g,std::chrono::microseconds(us),[&]{return count>=441||done;});
     }
     if(done&&!count)break;
     unsigned n=done?std::min(441u,count):441;
     unsigned take=done?n:std::min(count,count>=1700?441u:std::max(180u,count*441/1700));
     if(exact){
       take=std::min(count,n);silence+=n-take;
       for(unsigned j=0;j<take;j++)memcpy(d+2*j,fifo[(head+j)%8192],4);
     }else if(take){
       stretch+=n-take;
       for(unsigned j=0;j<n;j++){
         double pos=j*double(take)/n;
         unsigned a=unsigned(pos),b=std::min(a+1,take-1);
         for(int c=0;c<2;c++){
           int x=fifo[(head+a)%8192][c],y=fifo[(head+b)%8192][c];
           d[j*2+c]=x+(y-x)*(pos-a);
         }
       }
     }else silence+=n;
     head=(head+take)%8192;count-=take;ready.notify_all();
     g.unlock();
   size_t i=0; int retries=0;
   while(i<n){
     long k=writei(pcm,d+i*2,n-i);
     if(k<=0){
       if(k==-EPIPE)xruns++;
       if(!k||++retries>2||recover(pcm,k,1)<0){errors++;break;}
     }else i+=k;
   }
     sent+=i;g.lock();
     if(errors){ready.notify_all();return;}
   }
 }
 void report(){
   std::lock_guard<std::mutex> g(lock);
   printf("PCM sent %ld peak %ld xruns %ld errors %ld pending %u silence %ld stretch %ld\n",sent.load(),peak,xruns.load(),errors.load(),count,silence.load(),stretch.load());
 }
 void finish(){
   {std::lock_guard<std::mutex> g(lock);done=true;ready.notify_all();}
   if(worker.joinable())worker.join();
 }
 ~Sound(){finish();if(pcm)closepcm(pcm);}
};
static Sound sound;
struct Pad {
 int fd=-1,axis[ABS_CNT]={},tick=0,retry=0; bool automatic=false,quit=false;
 input_absinfo spec[ABS_CNT]={};
 bool key[KEY_CNT]={};
 int16_t b[16]={},stick[2]={},trig[2]={};
 bool init(){
   automatic=getenv("RIDGE_AUTO");
   if(automatic){puts("scripted player 1");return true;}
   return connectPad();
 }
 bool connectPad(){
   for(int i=0;i<256;i++){
     char dev[80];snprintf(dev,sizeof dev,"/dev/input/event%d",i);
     auto want=getenv("RIDGE_PAD");if(want&&strcmp(want,dev))continue;
     int f=open(dev,O_RDONLY|O_NONBLOCK|O_CLOEXEC);if(f<0)continue;
     unsigned char bits[(KEY_CNT+7)/8]={};
     if(ioctl(f,EVIOCGBIT(EV_KEY,sizeof bits),bits)<0||!(bits[BTN_SOUTH/8]&(1<<(BTN_SOUTH%8)))){close(f);continue;}
     fd=f;char name[128]={};ioctl(fd,EVIOCGNAME(127),name);
     printf("pad %s %s\n",dev,name);
     for(int a=0;a<ABS_CNT;a++)if(ioctl(fd,EVIOCGABS(a),&spec[a])==0)axis[a]=spec[a].value;
     return true;
   }
   return false;
 }
 void disconnect(){
   if(fd>=0)close(fd);
   fd=-1;
   memset(key,0,sizeof key);memset(spec,0,sizeof spec);memset(axis,0,sizeof axis);
   memset(b,0,sizeof b);memset(stick,0,sizeof stick);memset(trig,0,sizeof trig);
   retry=0;
   puts("Controller disconnected. Reconnect within 30 seconds.");
 }
 int norm(int a,bool trigger){
   auto& s=spec[a]; if(s.maximum<=s.minimum)return 0;
   double v=std::clamp((axis[a]-s.minimum)/double(s.maximum-s.minimum),0.,1.);
   if(!trigger)v=v*2-1;
   return fabs(v)<.09?0:int(v*32767);
 }
 void update(int t){
   tick=t;
   if(automatic){
     b[3]=t>=25&&t<35;
     b[0]=(t>=100&&t<380&&t%75<9)||(t>=540&&t<550);
     b[5]=t>=420&&t<520&&t%35<7;
     b[7]=(t>=196&&t<204)||(t>=395&&t<402&&!getenv("RIVALS"));
     trig[1]=t<550?0:(t%240<160?22000:14000);
     stick[0]=t<660?0:(getenv("WEAVE")&&(t-660)/390%2? -28500:28500);
     return;
   }
   if(fd<0){
     if(++retry>=1800){quit=true;return;}
     if(retry%30||!connectPad())return;
     retry=0;
   }
   input_event e;
   ssize_t got;
   while((got=read(fd,&e,sizeof e))==sizeof e){
     if(e.type==EV_KEY&&e.code<KEY_CNT)key[e.code]=e.value;
     if(e.type==EV_ABS&&e.code<ABS_CNT)axis[e.code]=e.value;
   }
   if(got>=0||(errno!=EAGAIN&&errno!=EINTR)){disconnect();return;}
   static const int map[]={BTN_SOUTH,BTN_WEST,BTN_SELECT,BTN_START,BTN_DPAD_UP,BTN_DPAD_DOWN,BTN_DPAD_LEFT,BTN_DPAD_RIGHT,BTN_EAST,BTN_NORTH,BTN_TL,BTN_TR,BTN_TL2,BTN_TR2,BTN_THUMBL,BTN_THUMBR};
   for(int i=0;i<16;i++)b[i]=key[map[i]];
   b[4]|=axis[ABS_HAT0Y]<0;b[5]|=axis[ABS_HAT0Y]>0;b[6]|=axis[ABS_HAT0X]<0;b[7]|=axis[ABS_HAT0X]>0;
   stick[0]=norm(ABS_X,false);stick[1]=norm(ABS_Y,false);
   trig[0]=b[12]||b[10]?32767:norm(ABS_Z,true);
   trig[1]=b[13]||b[11]?32767:norm(ABS_RZ,true);
   quit=b[2]&&b[3];
 }
 int16_t state(unsigned p,unsigned d,unsigned i,unsigned id){
   if(p)return 0;
   if(d==RETRO_DEVICE_JOYPAD&&id==RETRO_DEVICE_ID_JOYPAD_MASK){
     int mask=0;for(int j=0;j<16;j++)mask|=b[j]<<j;return mask;
   }
   if(d==RETRO_DEVICE_JOYPAD&&id<16)return b[id];
   if(d==RETRO_DEVICE_ANALOG&&i==RETRO_DEVICE_INDEX_ANALOG_LEFT&&id<2)return stick[id];
   if(d==RETRO_DEVICE_ANALOG&&i==RETRO_DEVICE_INDEX_ANALOG_BUTTON&&(id==12||id==13))return trig[id-12];
   return 0;
 }
};
static Pad pad;


