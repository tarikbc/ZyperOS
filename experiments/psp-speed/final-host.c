#define BENCH
#include "app-check.c"
#include <libretro.h>
#include <libretro_vulkan.h>
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdarg.h>
#include <time.h>
#include <pthread.h>
#define V(x) do {VkResult r_=(x);if(r_!=VK_SUCCESS){fprintf(stderr,"VK error %d at %d\n",r_,__LINE__);exit(2);}}while(0)
static struct retro_hw_render_callback hw;
static const struct retro_hw_render_context_negotiation_interface_vulkan *neg;
static struct retro_hw_render_interface_vulkan v;
static struct retro_vulkan_context ctx;
static VkSurfaceKHR surface;
static VkFence fences[3];
static unsigned slot, images, videos, nulls, width,height;
static unsigned long samples,nonzero;

static pthread_mutex_t qmutex=PTHREAD_RECURSIVE_MUTEX_INITIALIZER_NP;
static const char *lib;
static int extra;
static char **arg;
static char keys[256][128],vals[256][128];
static unsigned nopts;
static double now(void){struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec+1e-9*t.tv_nsec;}
static void lockq(void *p){pthread_mutex_lock(&qmutex);}
static void unlockq(void *p){pthread_mutex_unlock(&qmutex);}
static uint32_t sync_index(void *p){return slot;}
static uint32_t sync_mask(void *p){return 7;}
static void wait_slot(void *p){V(vkWaitForFences(v.device,1,&fences[slot],VK_TRUE,3000000000ull));}
/* These pinned PPSSPP builds submit on their own graphics queue. They
 * do not use frontend command buffers or scheduler semaphores. Stop on
 * any change of that contract. Only inspect an image in video refresh. */
static struct retro_vulkan_image last;
static bool pending, capture;
static unsigned shots;
static void sample(void);
static void signal_sem(void *p,VkSemaphore sem){assert(!sem);}
static void buffers(void *p,uint32_t n,const VkCommandBuffer *cs){assert(!n);}
static void image(void *p,const struct retro_vulkan_image *im,uint32_t n,const VkSemaphore *s,uint32_t family){
 assert(im && im->create_info.image && n==0);
 assert(family==VK_QUEUE_FAMILY_IGNORED || family==v.queue_index);
 last=*im;pending=true;
}
static void video(const void *d,unsigned w,unsigned h,size_t pitch){
 if(!d){nulls++;return;}
 assert(d==RETRO_HW_FRAME_BUFFER_VALID);
 width=w;height=h;videos++;
 if(!pending)return;
 VkSubmitInfo sub={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO};
 wait_slot(0);
 V(vkResetFences(v.device,1,&fences[slot]));
 lockq(0);V(vkQueueSubmit(v.queue,1,&sub,fences[slot]));unlockq(0);
 images++;
 if(capture) {wait_slot(0);assert(w==480 && h==270);sample();shots++;}
 pending=false;memset(&last,0,sizeof last);
}
static void audio(int16_t l,int16_t r){samples++;}
static size_t audio_many(const int16_t *s,size_t n){for(size_t i=0;i<2*n;i++)nonzero+=s[i]!=0;samples+=n;return n;}
static void poll(void){}
static int16_t input(unsigned a,unsigned b,unsigned c,unsigned d){return 0;}
static void logger(enum retro_log_level level,const char*fmt,...){
 if (level<RETRO_LOG_WARN && !getenv("VERBOSE"))return;
 va_list a;va_start(a,fmt);vfprintf(stderr,fmt,a);va_end(a);
}
static void opt(const char*k,const char*value){
 assert(nopts<256);
 snprintf(keys[nopts],128,"%s",k);snprintf(vals[nopts],128,"%s",value?value:"");nopts++;
}
static bool env(unsigned c,void *d){
 switch(c){
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)d=true;return true;
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((struct retro_log_callback*)d)->log=logger;return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*(const char**)d="/app";return true;
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
#ifdef HOST
   *(const char**)d=getenv("HOME");return getenv("HOME")!=NULL;
#else
   *(const char**)d="/data";return true;
#endif
 case RETRO_ENVIRONMENT_GET_LIBRETRO_PATH:*(const char**)d=lib;return true;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned*)d=2;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)d=false;return true;
 case RETRO_ENVIRONMENT_GET_LANGUAGE:*(unsigned*)d=RETRO_LANGUAGE_ENGLISH;return true;
 case RETRO_ENVIRONMENT_GET_AUDIO_VIDEO_ENABLE:*(unsigned*)d=3;return true;
 case RETRO_ENVIRONMENT_GET_TARGET_REFRESH_RATE:*(float*)d=60;return true;
 case RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER:*(unsigned*)d=RETRO_HW_CONTEXT_VULKAN;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:d=((struct retro_core_options_v2_intl*)d)->us; /* fall through */
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:{
   struct retro_core_options_v2 *o=d;nopts=0;
   for(const struct retro_core_option_v2_definition *a=o->definitions;a&&a->key;a++)opt(a->key,a->default_value?a->default_value:a->values[0].value);
   return true;}
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:d=(void*)((struct retro_core_options_intl*)d)->us; /* fall through */
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:{
   nopts=0; for(const struct retro_core_option_definition *a=d;a&&a->key;a++)opt(a->key,a->default_value?a->default_value:a->values[0].value);
   return true;}
 case RETRO_ENVIRONMENT_SET_VARIABLES:{
   nopts=0; for(const struct retro_variable *a=d;a&&a->key;a++){const char*q=strchr(a->value,';');if(q){q++;while(*q==' ')q++;opt(a->key,q);vals[nopts-1][strcspn(vals[nopts-1],"|")]=0;}}return true;}
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
   struct retro_variable *a=d; size_t len=strlen(a->key);a->value=NULL;
   if(!strcmp(a->key,"ppsspp_inflight_frames")) {a->value="No buffer";return true;}
   for(int i=0;i<extra;i++)if(!strncmp(arg[i],a->key,len)&&arg[i][len]=='='){a->value=arg[i]+len+1;return true;}
   for(unsigned i=0;i<nopts;i++)if(!strcmp(keys[i],a->key)){a->value=vals[i];return true;}
   return false;}
 case RETRO_ENVIRONMENT_SET_HW_RENDER:
   hw=*(struct retro_hw_render_callback*)d;return hw.context_type==RETRO_HW_CONTEXT_VULKAN;
 case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT:
   ((struct retro_hw_render_context_negotiation_interface*)d)->interface_version=1;return true;
 case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE:
   neg=d;return neg->interface_type==RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN;
 case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE:
   *(const struct retro_hw_render_interface_vulkan**)d=&v;return !!v.device;
 default:return false;
 }
}
static void startvk(void){
 VkApplicationInfo app={.sType=VK_STRUCTURE_TYPE_APPLICATION_INFO,.apiVersion=VK_API_VERSION_1_0,.pApplicationName="PSP check"};
 const char *ext[]={"VK_KHR_get_physical_device_properties2","VK_KHR_surface","VK_EXT_headless_surface","VK_KHR_get_surface_capabilities2","VK_KHR_external_memory_capabilities","VK_KHR_external_semaphore_capabilities"};
 VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,.enabledExtensionCount=sizeof ext/sizeof ext[0],.ppEnabledExtensionNames=ext,.pApplicationInfo=neg&&neg->get_application_info?neg->get_application_info():&app};
 V(vkCreateInstance(&ci,NULL,&v.instance));
 uint32_t n=1; VkPhysicalDevice gpu;
 V(vkEnumeratePhysicalDevices(v.instance,&n,&gpu));assert(n==1);
 VkPhysicalDeviceProperties p;vkGetPhysicalDeviceProperties(gpu,&p);
 printf("GPU=%s negotiation=%u\n",p.deviceName,neg?neg->interface_version:0);
#ifndef HOST
 assert(strstr(p.deviceName,"Mali-G31")!=NULL);
#endif
 VkPhysicalDeviceFeatures empty={0};
 VkHeadlessSurfaceCreateInfoEXT create={.sType=VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
 PFN_vkCreateHeadlessSurfaceEXT createSurface=(PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(v.instance,"vkCreateHeadlessSurfaceEXT");
 assert(createSurface);
 V(createSurface(v.instance,&create,NULL,&surface));
 if(neg&&neg->create_device) {
  const char *want[]={"VK_KHR_bind_memory2","VK_KHR_get_memory_requirements2","VK_KHR_dedicated_allocation","VK_KHR_maintenance1","VK_KHR_image_format_list","VK_KHR_sampler_ycbcr_conversion"};
  const char *on[6];unsigned non=0;uint32_t count=0;
  V(vkEnumerateDeviceExtensionProperties(gpu,NULL,&count,NULL));
  VkExtensionProperties *props=calloc(count,sizeof(*props));assert(props);
  V(vkEnumerateDeviceExtensionProperties(gpu,NULL,&count,props));
  for(size_t i=0;i<sizeof want/sizeof want[0];i++)for(unsigned j=0;j<count;j++)if(!strcmp(props[j].extensionName,want[i])){on[non++]=want[i];break;}
  free(props);printf("device extensions %u\n",non);
  assert(neg->create_device(&ctx,v.instance,gpu,surface,vkGetInstanceProcAddr,on,non,NULL,0,&empty));
 }else{
  uint32_t q=0,nq=16; VkQueueFamilyProperties qp[16];vkGetPhysicalDeviceQueueFamilyProperties(gpu,&nq,qp);
  while(q<nq && !(qp[q].queueFlags&VK_QUEUE_GRAPHICS_BIT))q++;
  assert(q<nq);float prior=1;
  VkDeviceQueueCreateInfo qc={.sType=VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,.queueFamilyIndex=q,.queueCount=1,.pQueuePriorities=&prior};
  VkDeviceCreateInfo dc={.sType=VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,.queueCreateInfoCount=1,.pQueueCreateInfos=&qc};
  V(vkCreateDevice(gpu,&dc,NULL,&ctx.device));vkGetDeviceQueue(ctx.device,q,0,&ctx.queue);ctx.queue_family_index=q;
 }
 assert(ctx.device&&ctx.queue);
 v.interface_type=RETRO_HW_RENDER_INTERFACE_VULKAN;v.interface_version=RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
 v.device=ctx.device;v.gpu=gpu;v.queue=ctx.queue;v.queue_index=ctx.queue_family_index;
 v.get_device_proc_addr=vkGetDeviceProcAddr;v.get_instance_proc_addr=vkGetInstanceProcAddr;
 v.set_image=image;v.get_sync_index=sync_index;v.get_sync_index_mask=sync_mask;v.set_command_buffers=buffers;v.wait_sync_index=wait_slot;
 v.lock_queue=lockq;v.unlock_queue=unlockq;v.set_signal_semaphore=signal_sem;
 VkFenceCreateInfo fc={.sType=VK_STRUCTURE_TYPE_FENCE_CREATE_INFO,.flags=VK_FENCE_CREATE_SIGNALED_BIT};
 for(int i=0;i<3;i++)V(vkCreateFence(v.device,&fc,NULL,&fences[i]));
 assert(hw.context_reset);hw.context_reset();
}
static void finishvk(void){
 V(vkDeviceWaitIdle(v.device));
 
 for(int i=0;i<3;i++)vkDestroyFence(v.device,fences[i],NULL);
 if(neg&&neg->destroy_device)neg->destroy_device();else vkDestroyDevice(v.device,NULL);
 vkDestroySurfaceKHR(v.instance,surface,NULL);vkDestroyInstance(v.instance,NULL);
}
#include "readback.inc"
#define FN(name) __typeof__(&retro_##name) f_##name=dlsym(h,"retro_" #name);assert(f_##name)
#ifdef HOST
#include <execinfo.h>
#include <signal.h>
static void fault(int sig) { void *pcs[32];int n=backtrace(pcs,32);backtrace_symbols_fd(pcs,n,2);_exit(128+sig);}
#endif
int main(int argc,char**argv){
#ifdef HOST
 signal(SIGSEGV,fault); signal(SIGABRT,fault);
#endif
 setbuf(stdout,NULL);
#ifndef HOST
 isolation();
#endif
 assert(argc>=4);lib=argv[1];extra=argc-4;arg=argv+4;int steps=atoi(argv[3]);assert(steps>=120&&steps<=200);
 FILE *f=fopen(argv[2],"rb");assert(f);fseek(f,0,SEEK_END);long sz=ftell(f);assert(sz>0&&sz<=65536);rewind(f);
 void*data=malloc(sz);assert(data&&fread(data,1,sz,f)==(size_t)sz);fclose(f);
 double t0=now();
 void *h=dlopen(lib,RTLD_LOCAL|RTLD_NOW);if(!h){puts(dlerror());return 1;}
 FN(set_environment);FN(set_video_refresh);FN(set_input_state);FN(set_input_poll);FN(set_audio_sample);FN(set_audio_sample_batch);
 FN(get_system_info);FN(get_system_av_info);FN(init);FN(load_game);FN(run);FN(unload_game);FN(deinit);FN(get_memory_data);FN(get_memory_size);
 f_set_environment(env); f_set_video_refresh(video);f_set_input_state(input);f_set_input_poll(poll);f_set_audio_sample(audio);f_set_audio_sample_batch(audio_many);
 struct retro_system_info info={0}; f_get_system_info(&info);printf("core=%s version=%s fullpath=%d\n",info.library_name,info.library_version,info.need_fullpath);
 f_init();struct retro_game_info g={.path=argv[2]};assert(f_load_game(&g));assert(hw.context_type==RETRO_HW_CONTEXT_VULKAN);
 startvk(); struct retro_system_av_info av={0};f_get_system_av_info(&av);
 printf("start=%.3f fps=%.3f audio=%.0f opts=%u\n",now()-t0,av.timing.fps,av.timing.sample_rate,nopts);

 double lim=now()+18;
 while(!samples && now()<lim){wait_slot(0);f_run();slot=(slot+1)%3;usleep(16000);}
 assert(samples&&images);
 unsigned *ptr=f_get_memory_data(RETRO_MEMORY_SYSTEM_RAM);
 assert(ptr&&f_get_memory_size(RETRO_MEMORY_SYSTEM_RAM)>0xa00800);
 volatile unsigned *box=ptr+0xa00000/4;
 for(unsigned i=0;box[16]<10 && i<80;i++){wait_slot(0);f_run();slot=(slot+1)%3;}
 assert(box[0]==0x5a595356 && box[16]>=10);
 V(vkDeviceWaitIdle(v.device));
 double times[200]={0};unsigned start=box[16],count=0,first=images;
 double begin=now();
 while(box[16]<start+(unsigned)steps && count<(unsigned)steps && now()<lim){
    double a=now();wait_slot(0);f_run();slot=(slot+1)%3;times[count++]=now()-a;
 }
 V(vkDeviceWaitIdle(v.device));
 double elapsed=now()-begin;
 unsigned end=box[16],made=images-first;
 assert(count==(unsigned)steps && end==start+count && made==count);
 printf("MEASURE begin=%u end=%u calls=%u images=%u elapsed=%.6f fps=%.3f hash60=%08x hash120=%08x list=%08x sync=%08x\n",start,end,count,made,elapsed,made/elapsed,box[92],box[152],box[10],box[11]);
 printf("MS");for(unsigned i=0;i<count;i++)printf(" %.3f",times[i]*1000);puts("");
 assert(end>=start+(unsigned)steps && made>0 && box[11]==0 && box[92]==0xf1402000 && box[152]==0xf211a000);
 capture=true;
 for(unsigned i=0;i<3;i++){wait_slot(0);f_run();slot=(slot+1)%3;}
 V(vkDeviceWaitIdle(v.device));assert(shots==3);
 if(hw.context_destroy)hw.context_destroy();
 f_unload_game(); finishvk();f_deinit();free(data);
 puts("PSP_TEST_DONE=1");return 0;
}
