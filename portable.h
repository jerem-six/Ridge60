#include <sys/ioctl.h>
#include <poll.h>
#include <signal.h>
#include <drm.h>
#include <drm_mode.h>
#include <drm_fourcc.h>
static volatile sig_atomic_t stopNow;
struct Monitor {
 int buffers=5; std::vector<unsigned> seq; int fd=-1,front=0,pending=-1,events=0;
 uint32_t connector=0,scan[8]={},first=0,last=0;
 GLuint target[8]={};
 drm_mode_crtc old{};
 bool active=false;
 bool call(unsigned long req,void* arg){
   if(ioctl(fd,req,arg)==0)return true;
   fprintf(stderr,"ioctl %lx ",req);perror("DRM");return false;
 }
 bool setup(EGLDisplay display,GLuint depth){
   fd=open(getenv("RIDGE_KMS")?getenv("RIDGE_KMS"):"/dev/dri/card0",O_RDWR|O_CLOEXEC);
   if(fd<0)return false;
   FILE* cf=fopen(getenv("RIDGE_CONNECTOR")?getenv("RIDGE_CONNECTOR"):"/sys/class/drm/card0-HDMI-A-1/connector_id","r");
   if(!cf||fscanf(cf,"%u",&connector)!=1)return false;
   fclose(cf);
   drm_mode_get_connector c{}; c.connector_id=connector;
   if(!call(DRM_IOCTL_MODE_GETCONNECTOR,&c)||!c.count_modes||c.connection!=1)return false;
   std::vector<drm_mode_modeinfo> modes(c.count_modes);
   c.modes_ptr=(uintptr_t)modes.data(); c.count_props=c.count_encoders=0;
   if(!call(DRM_IOCTL_MODE_GETCONNECTOR,&c))return false;
   drm_mode_get_encoder enc{};enc.encoder_id=c.encoder_id;
   if(!call(DRM_IOCTL_MODE_GETENCODER,&enc))return false;
   old.crtc_id=enc.crtc_id;
   if(!call(DRM_IOCTL_MODE_GETCRTC,&old)||!old.mode_valid||!old.fb_id)return false;
   old.set_connectors_ptr=(uintptr_t)&connector;old.count_connectors=1;
   auto mode=old;
   bool found=false;
   for(auto m:modes)if(m.hdisplay==640&&m.vdisplay==480&&!(m.flags&DRM_MODE_FLAG_INTERLACE)&&m.clock>=25170&&m.clock<=25200){
     mode.mode=m;found=true;break;
   }
   if(!found)return false;
   auto import=(PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
   using Attach=void(*)(GLenum,void*);
   auto attach=(Attach)eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES");
   if(!import||!attach)return false;
   for(int i=0;i<buffers;i++){
     drm_mode_create_dumb d{};d.width=640;d.height=480;d.bpp=32;
     if(!call(DRM_IOCTL_MODE_CREATE_DUMB,&d))return false;
     drm_mode_fb_cmd2 fb{};fb.width=640;fb.height=480;fb.pixel_format=DRM_FORMAT_XRGB8888;fb.handles[0]=d.handle;fb.pitches[0]=d.pitch;
     if(!call(DRM_IOCTL_MODE_ADDFB2,&fb))return false;
     scan[i]=fb.fb_id;
     drm_prime_handle ph{};ph.handle=d.handle;ph.flags=DRM_CLOEXEC|DRM_RDWR;
     if(!call(DRM_IOCTL_PRIME_HANDLE_TO_FD,&ph))return false;
     EGLint at[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_LINUX_DRM_FOURCC_EXT,DRM_FORMAT_XRGB8888,EGL_DMA_BUF_PLANE0_FD_EXT,ph.fd,EGL_DMA_BUF_PLANE0_OFFSET_EXT,0,EGL_DMA_BUF_PLANE0_PITCH_EXT,int(d.pitch),EGL_NONE};
     auto image=import(display,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,nullptr,at);close(ph.fd);
     if(!image){printf("import %x\n",eglGetError());return false;}
     GLuint rb;glGenRenderbuffers(1,&rb);glBindRenderbuffer(GL_RENDERBUFFER,rb);attach(GL_RENDERBUFFER,image);
     glGenFramebuffers(1,&target[i]);glBindFramebuffer(GL_FRAMEBUFFER,target[i]);
     glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,rb);
     glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,depth); if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE||glGetError())return false;
   }
   signal(SIGTERM,[](int){stopNow=1;});signal(SIGINT,[](int){stopNow=1;});signal(SIGHUP,[](int){stopNow=1;});
   mode.fb_id=scan[0];mode.x=mode.y=0;
   copy(0);glFinish();
   if(!call(DRM_IOCTL_MODE_SETCRTC,&mode))return false;
   active=true;
   printf("HDMI %u %s clock %u totals %u x %u restore %s\n",connector,mode.mode.name,mode.mode.clock,mode.mode.htotal,mode.mode.vtotal,old.mode.name);
   return true;
 }
 void copy(int i){
   glDisable(GL_SCISSOR_TEST);
   glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,target[i]);
   glBlitFramebuffer(0,0,640,480,0,0,640,480,GL_COLOR_BUFFER_BIT,GL_NEAREST);
   glBindFramebuffer(GL_FRAMEBUFFER,fbo);glFlush();
 }
 bool wait(){
   if(pending<0)return true;
   pollfd p{fd,POLLIN,0};drm_event_vblank e{};
   if(poll(&p,1,2000)<=0||read(fd,&e,sizeof e)!=sizeof e||e.base.type!=DRM_EVENT_FLIP_COMPLETE)return false;
   if(!events)first=e.sequence;
   seq.push_back(e.sequence);events++;last=e.sequence;front=pending;pending=-1;return true;
 }
 bool show(int next){
   if(stopNow)return false;
   drm_mode_crtc_page_flip flip{};flip.crtc_id=old.crtc_id;flip.fb_id=scan[next];flip.flags=DRM_MODE_PAGE_FLIP_EVENT;
   if(!call(DRM_IOCTL_MODE_PAGE_FLIP,&flip))return false;
   pending=next;return true;
 }
 bool restore(){
   if(!active)return true;
   wait();
   if(!call(DRM_IOCTL_MODE_SETCRTC,&old))return false;
   FILE* f=fopen("sequence.txt","w");if(f){for(auto q:seq)fprintf(f,"%u\n",q);fclose(f);}active=false;printf("HDMI flips %d refresh spans %u restored %s\n",events,last-first+1,old.mode.name);
   close(fd);return true;
 }
 ~Monitor(){restore();}
};

#include <thread>
#include <mutex>
#include <condition_variable>
struct Pipe {
 Monitor& screen;
 std::mutex m;
 std::condition_variable cv;
 int produced=0,shown=0;
 bool done=false,error=false;
 std::thread t;
 Pipe(Monitor& s):screen(s),t([this](){
  std::unique_lock<std::mutex> lk(m);
  while(true){
    cv.wait(lk,[&]{return produced>shown||done;});
    if(produced==shown)break;
    int id=(shown+1)%screen.buffers;
    lk.unlock();
    bool ok=screen.show(id)&&screen.wait();
    lk.lock();
    if(!ok){error=true;cv.notify_all();break;}
    shown++;cv.notify_all();
  }
 }){}
 bool acquire(){
  std::unique_lock<std::mutex> lk(m);
  cv.wait(lk,[&]{return error||produced-shown<screen.buffers-1;});
  fbo=screen.target[(produced+1)%screen.buffers];return !error&&!stopNow;
 }
 void commit(){std::lock_guard<std::mutex> g(m);produced++;cv.notify_all();}
 void finish(){
  {std::lock_guard<std::mutex> g(m);done=true;cv.notify_all();}
  if(t.joinable())t.join();
 }
 ~Pipe(){finish();}
};
