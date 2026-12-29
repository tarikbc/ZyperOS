#define _GNU_SOURCE
#include <stdio.h>
#include <errno.h>
#include <assert.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/prctl.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <vulkan/vulkan.h>
static void isolation(void) {
 struct statvfs fs;
 assert(getpid()==1);
 assert(prctl(PR_GET_NO_NEW_PRIVS,0,0,0,0)==1);
 assert(prctl(PR_GET_SECCOMP,0,0,0,0)==2);
 assert(access("/mnt/SDCARD",F_OK)<0&&access("/proc/2",F_OK)<0&&access("/dev/mmcblk0",F_OK)<0);
 assert(access("/dev/input",F_OK)<0&&access("/dev/snd",F_OK)<0&&access("/dev/dri/card0",F_OK)<0);
 assert(access("/tmp/zyperos-screen",F_OK)<0&&access("/usr/share/zyperos",F_OK)<0);
 assert(statvfs("/app",&fs)==0 && (fs.f_flag&ST_RDONLY));
 assert(statvfs("/sys",&fs)==0 && (fs.f_flag&ST_RDONLY));
 assert(socket(AF_INET,SOCK_STREAM,0)<0 && errno==EPERM);
 int fd=open("/dev/dri/renderD128",O_RDWR|O_CLOEXEC);assert(fd>=0);close(fd);
 FILE *f=fopen("/proc/self/status","r"); assert(f);char line[256];int ok=0;
 while(fgets(line,sizeof line,f)) if(!strncmp(line,"CapEff:",7)) {printf("%s",line);ok=strstr(line,"0000000000000000")!=NULL;}
 fclose(f);assert(ok);
 puts("ISOLATION_PASS");
}
#ifndef BENCH
int main(void){
 setbuf(stdout,NULL); isolation();
 VkInstance v;VkInstanceCreateInfo ci={.sType=VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
 VkResult r=vkCreateInstance(&ci,NULL,&v);printf("instance=%d\n",r);if(r)return 2;
 uint32_t n=1;VkPhysicalDevice dev;r=vkEnumeratePhysicalDevices(v,&n,&dev);
 printf("devices=%u status=%d\n",n,r); if(r||!n)return 3;
 VkPhysicalDeviceProperties p;vkGetPhysicalDeviceProperties(dev,&p);
 printf("GPU=%s api=%u.%u\n",p.deviceName,VK_VERSION_MAJOR(p.apiVersion),VK_VERSION_MINOR(p.apiVersion));vkDestroyInstance(v,NULL);
 puts("PROBE_DONE");return 0;
}
#endif
