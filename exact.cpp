#include "libretro.h"
#include <gbm.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <fcntl.h>
#include <dlfcn.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <chrono>
#include <vector>
#include <unistd.h>
static retro_hw_render_callback hw{};
static char path[4096];
static int frames,dups; static long samples;static double rate=60;static bool vb;
static GLuint fbo;
static int scaled;
static void scaleBlit(GLint a,GLint b,GLint c,GLint d,GLint x,GLint y,GLint u,GLint v,GLbitfield mask,GLenum filter){
 GLint dst;
 glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&dst);
 if(GLuint(dst)==fbo && mask==GL_COLOR_BUFFER_BIT && x==0 && u==320 && abs(y-v)==240){
   x*=2;y*=2;u*=2;v*=2;scaled++;
   filter=getenv("POINT")?GL_NEAREST:GL_LINEAR;
 }
 glBlitFramebuffer(a,b,c,d,x,y,u,v,mask,filter);
}
static void logmsg(retro_log_level level,const char *fmt,...){
 if(level<RETRO_LOG_WARN)return;
 va_list args;va_start(args,fmt);vfprintf(stderr,fmt,args);va_end(args);
}
static bool env(unsigned c,void *d){
 switch(c){
 case RETRO_ENVIRONMENT_SET_HW_RENDER:{
 auto h=(retro_hw_render_callback*)d;
 h->get_current_framebuffer=[]()->uintptr_t{return fbo;};
 h->get_proc_address=[](const char*n)->retro_proc_address_t{if(getenv("SCALE")&&!strcmp(n,"glBlitFramebuffer"))return (retro_proc_address_t)scaleBlit;return eglGetProcAddress(n);};
 hw=*h;return true;}
 case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:*(unsigned*)d=RETRO_HW_CONTEXT_OPENGLES3;return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)d=path;return true;
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((retro_log_callback*)d)->log=logmsg;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:case RETRO_ENVIRONMENT_SET_GEOMETRY:
 case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO: if(c==RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO) rate=((retro_system_av_info*)d)->timing.fps;return true;case RETRO_ENVIRONMENT_SET_VARIABLES:return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)d=true;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)d=false;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
 auto v=(retro_variable*)d;
 if(getenv("SCALE")&&strstr(v->key,"_internal_resolution")){v->value="320x240";return true;}
 if(getenv("STRIP")&&strstr(v->key,"_alpha_sorting")){v->value="per-strip (fast, least accurate)";return true;}
 if(strstr(v->key,"_vblank_pacing")){vb=true;v->value="enabled";return true;}
 if(strstr(v->key,"_threaded_rendering")){v->value="enabled";return true;}
 if(strstr(v->key,"_auto_skip_frame")){v->value="disabled";return true;}
 if(strstr(v->key,"_frame_skipping")){v->value="disabled";return true;}
 v->value=nullptr;return false;}
 case RETRO_ENVIRONMENT_SHUTDOWN:exit(5);
 default:return false;
 }}
static unsigned width,height;
static void video(const void*d,unsigned w,unsigned h,size_t){
 if(d==RETRO_HW_FRAME_BUFFER_VALID){frames++;width=w;height=h;}else dups++;
}
#include "portable.h"
#include "exact-io.h"
#include <sched.h>
#include <dirent.h>
static void isolateEmu(){
 DIR* dir=opendir("/proc/self/task");if(!dir)return;
 while(auto item=readdir(dir)){
   int id=atoi(item->d_name);if(!id)continue;
   char buf[128];snprintf(buf,sizeof buf,"/proc/self/task/%d/comm",id);
   FILE*f=fopen(buf,"r");if(!f)continue;
   bool emu=fgets(buf,sizeof buf,f)&&strstr(buf,"Flycast-emu");fclose(f);
   cpu_set_t cpus;CPU_ZERO(&cpus);
   if(emu)CPU_SET(3,&cpus);else {CPU_SET(0,&cpus);CPU_SET(1,&cpus);CPU_SET(2,&cpus);}
   if(sched_setaffinity(id,sizeof cpus,&cpus))perror("affinity");
   else if(emu)puts("Flycast-emu CPU3");
 }
 closedir(dir);
}
int main(int argc,char**argv){
 setbuf(stdout,nullptr);if(!getcwd(path,sizeof(path)))return 6;
 if(argc<4||!pad.init())return 51;
 auto gbm=gbm_create_device(open(getenv("RIDGE_GPU")?getenv("RIDGE_GPU"):"/dev/dri/card1",O_RDWR));
 if(!gbm)return 1;
 auto display=eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR,gbm,nullptr);
 if(!eglInitialize(display,nullptr,nullptr))return 2;
 EGLint attr[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_SURFACE_TYPE,0,EGL_NONE};
 EGLConfig cfg;EGLint n;
 if(!eglChooseConfig(display,attr,&cfg,1,&n)||!n)return 3;
 EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 auto ctx=eglCreateContext(display,cfg,EGL_NO_CONTEXT,ca);
 if(!eglMakeCurrent(display,EGL_NO_SURFACE,EGL_NO_SURFACE,ctx))return 4;
 printf("GPU %s %s\n",glGetString(GL_RENDERER),glGetString(GL_VERSION));
 if(!strstr((const char*)glGetString(GL_RENDERER),"Mali"))return 6;
 if(argc!=5||(strcmp(argv[4],"load")&&strcmp(argv[4],"cold")))return 7;
 GLuint color,z;
 glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
 glGenRenderbuffers(1,&color);glBindRenderbuffer(GL_RENDERBUFFER,color);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_RGBA8,640,480);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,color);
 glGenRenderbuffers(1,&z);glBindRenderbuffer(GL_RENDERBUFFER,z);
 glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,640,480);
 glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,z);
 if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)return 11;
 void*core=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!core){puts(dlerror());return 7;}
 #define API(x) auto x=(decltype(&::x))dlsym(core,#x);if(!x)return 8
 API(retro_serialize_size);API(retro_serialize);API(retro_unserialize);API(retro_get_system_av_info);API(retro_init);API(retro_deinit);API(retro_load_game);API(retro_run);API(retro_unload_game);
 API(retro_set_environment);API(retro_set_video_refresh);API(retro_set_audio_sample);API(retro_set_audio_sample_batch);API(retro_set_input_poll);API(retro_set_input_state);
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample([](int16_t l,int16_t r){int16_t pair[]={l,r};sound.push(pair,1);});
 retro_set_audio_sample_batch([](const int16_t*d,size_t n){return sound.push(d,n);});retro_set_input_poll([](){});retro_set_input_state([](unsigned p,unsigned d,unsigned i,unsigned id)->int16_t{return pad.state(p,d,i,id);});
 retro_init();char file[4096];
 const char* game=pad.automatic?nullptr:getenv("RIDGE_GAME");
 if(!realpath(game?game:"../ridgeline.elf",file)){perror("game");return 9;}
 retro_game_info info{file,nullptr,0,nullptr};
 if(!retro_load_game(&info)||!hw.context_reset)return 9;
 API(retro_set_controller_port_device);
 retro_set_controller_port_device(0,RETRO_DEVICE_JOYPAD);
 hw.context_reset();


 retro_system_av_info av{};retro_get_system_av_info(&av);rate=av.timing.fps;
 using Clock=std::chrono::steady_clock;
 int warm=atoi(argv[2]), ticks=atoi(argv[3]); bool pilot=argc>4&&!strcmp(argv[4],"pilot");
 auto snap=[&](int tick){
 glBindFramebuffer(GL_FRAMEBUFFER,fbo);
 std::vector<unsigned> px(640*480);
 glReadPixels(0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
 unsigned hash=2166136261u;int nonblack=0;
 for(auto x:px){hash=(hash^x)*16777619u;nonblack+=(x&0xffffff)!=0;}
 char file[64];snprintf(file,sizeof file,"frame%d.raw",tick);
 FILE *f=fopen(file,"wb");if(!f)exit(15);
 fwrite(px.data(),4,px.size(),f);fclose(f);
 printf("snap %d %08x nonblack %d glerr %x\n",tick,hash,nonblack,glGetError());
 };
 auto temp=[](){int mx=0;for(int j=0;j<4;j++){char fn[120];snprintf(fn,sizeof fn,"/sys/class/thermal/thermal_zone%d/temp",j);FILE*f=fopen(fn,"r");int t=0;if(f){if(fscanf(f,"%d",&t)==1&&t>mx)mx=t;fclose(f);}}return mx;};
 for(int i=1;i<=warm;i++){
 retro_run();glFlush();
 if(i%300==0){printf("warm %d rendered %d dup %d samples %ld rate %.5f vb %d temp %d\n",i,frames,dups,samples,rate,vb,temp()); if(temp()>84000)return 18;if(pilot)snap(i);}
 }
 glFinish();
 if(argc>4&&!strcmp(argv[4],"load")){
  FILE*f=fopen("../drive.state","rb");if(!f)return 23;
  fseek(f,0,SEEK_END);size_t size=ftell(f);rewind(f);
  std::vector<unsigned char> state(size);
  if(fread(state.data(),1,size,f)!=size)return 24;
  fclose(f);if(!retro_unserialize(state.data(),size))return 25;
  for(int i=0;i<120;i++){retro_run();glFlush();}
  glFinish();
 }
 snap(warm);frames=dups=0;samples=0;scaled=0;
 std::vector<long> dt;dt.reserve(ticks);
 Monitor screen; if(getenv("RING"))screen.buffers=std::max(3,std::min(8,atoi(getenv("RING")))); if(!screen.setup(display,z))return 41; GLsync fence[2]={};
 if(getenv("SCALE"))return 30;
 puts("Native 640x480 | GPU fence limit 2 | separate HDMI queue");
 if(getenv("RIDGE_PIN"))isolateEmu();
 if(!sound.init())return 52;
 int skip=getenv("RIDGE_SETUP")?atoi(getenv("RIDGE_SETUP")):0;
 bool inspect=getenv("RIDGE_INSPECT");
 bool hot=false;int peakTemp=0;
 Pipe pipe(screen);auto start=Clock::now(),prev=start;
 for(int i=1-skip;i<=ticks;i++){
 auto& slot=fence[(i+skip)%2];
 if(slot){
   GLenum result=glClientWaitSync(slot,0,2000000000ull);
   if(result!=GL_ALREADY_SIGNALED&&result!=GL_CONDITION_SATISFIED)return 31;
   glDeleteSync(slot);
 }
 int before=frames;
 if(!pipe.acquire()){pipe.finish();sound.finish();screen.restore();retro_unload_game();if(hw.context_destroy)hw.context_destroy();retro_deinit();return 45;}
 pad.update(i+skip);
 if(pad.quit)ticks=i;
 if(i%30==0){
   peakTemp=std::max(peakTemp,temp());
   if(peakTemp>=83000||getenv("RIDGE_TEST_STOP")){hot=true;ticks=i;}
 }
 retro_run();
 slot=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);
 if(!slot)return 32;
 glFlush();
 if(glGetError())return 42;if(frames!=before)pipe.commit(); if(inspect&&(i+skip)%75==0)snap(i+skip);
 if(i==0&&!hot){
   glFinish();
   {std::unique_lock<std::mutex> lk(pipe.m);pipe.cv.wait(lk,[&]{return pipe.shown==pipe.produced||pipe.error;});if(pipe.error)return 46;
   }
   sound.report();sound.measure();
   screen.events=0;screen.seq.clear();screen.first=screen.last=0;
   frames=dups=0;samples=0;start=prev=Clock::now();continue;
 }
 if(i==ticks){glFinish();pipe.finish();if(pipe.error||screen.events!=frames)return 43;}
 auto now=Clock::now();if(i>0)dt.push_back(std::chrono::duration_cast<std::chrono::microseconds>(now-prev).count());prev=now;
 if(i%300==0){int t=temp();printf("progress %d rendered %d samples %ld temp %d\n",i,frames,samples,t);sound.report();}
 }
 sound.finish();if(sound.drain(sound.pcm)<0)sound.errors++;sound.report();
 fbo=screen.target[screen.front]; if(!screen.restore())return 44; double wall=std::chrono::duration<double>(prev-start).count();
 printf("Peak sensor %d\n",peakTemp);
 if(hot){puts("Early stop, unscored");retro_unload_game();if(hw.context_destroy)hw.context_destroy();retro_deinit();return 18;}
 printf("result ticks %d rate %.6f wall %.6f speed %.4f rendered %d fps %.4f dup %d samples %ld audio_speed %.4f vb %d dimensions %ux%u\n",ticks,rate,wall,100*ticks/wall/rate,frames,frames/wall,dups,samples,100*samples/44100./wall,vb,width,height);
 for(auto f:fence)if(f)glDeleteSync(f);snap(warm+ticks+skip);
 printf("scaled %d output 640x480\n",scaled);
 bool badScale=getenv("SCALE")&&(!frames||scaled!=frames||frames+dups!=ticks);
 FILE *times=fopen("times.txt","w");if(!times)return 16;
 for(auto d:dt)fprintf(times,"%ld\n",d);
 fclose(times);
 retro_unload_game();if(hw.context_destroy)hw.context_destroy();retro_deinit();if(badScale)return 26;return !sound.errors&&sound.sent&&width==640&&height==480&&frames+dups==ticks&&frames>0&&vb?0:10;
}




