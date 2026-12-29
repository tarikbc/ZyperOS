/* Validate only after a timed segment. No image from a player's game is recorded. */
static void sample(void){
 if(!last.create_info.image||!width||!height||width>1920||height>1440){puts("no image");return;}
 VkFormat fmt=last.create_info.format;
 if(fmt!=VK_FORMAT_R8G8B8A8_UNORM&&fmt!=VK_FORMAT_R8G8B8A8_SRGB&&fmt!=VK_FORMAT_B8G8R8A8_UNORM&&fmt!=VK_FORMAT_B8G8R8A8_SRGB){printf("unknown-format %d\n",fmt);return;}
 VkDeviceSize bytes=(VkDeviceSize)width*height*4;
 VkBufferCreateInfo bi={.sType=VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO,.size=bytes,.usage=VK_BUFFER_USAGE_TRANSFER_DST_BIT,.sharingMode=VK_SHARING_MODE_EXCLUSIVE};
 VkBuffer buf;V(vkCreateBuffer(v.device,&bi,0,&buf));
 VkMemoryRequirements req;vkGetBufferMemoryRequirements(v.device,buf,&req);
 VkPhysicalDeviceMemoryProperties props;vkGetPhysicalDeviceMemoryProperties(v.gpu,&props);
 uint32_t flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
 unsigned j=0;while(j<props.memoryTypeCount && (!(req.memoryTypeBits&(1u<<j)) || (props.memoryTypes[j].propertyFlags&flags)!=flags))j++;
 assert(j<props.memoryTypeCount);
 VkMemoryAllocateInfo ai={.sType=VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,.allocationSize=req.size,.memoryTypeIndex=j};
 VkDeviceMemory mem;V(vkAllocateMemory(v.device,&ai,0,&mem));V(vkBindBufferMemory(v.device,buf,mem,0));
 VkCommandPool pool;VkCommandPoolCreateInfo pc={.sType=VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,.queueFamilyIndex=v.queue_index};
 V(vkCreateCommandPool(v.device,&pc,0,&pool));
 VkCommandBuffer b;VkCommandBufferAllocateInfo ca={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,.commandPool=pool,.level=VK_COMMAND_BUFFER_LEVEL_PRIMARY,.commandBufferCount=1};
 V(vkAllocateCommandBuffers(v.device,&ca,&b));
 VkCommandBufferBeginInfo cb={.sType=VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
 V(vkBeginCommandBuffer(b,&cb));
 VkImageLayout l=last.image_layout==VK_IMAGE_LAYOUT_GENERAL?VK_IMAGE_LAYOUT_GENERAL:VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
 VkImageMemoryBarrier mb={.sType=VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,.srcAccessMask=VK_ACCESS_MEMORY_WRITE_BIT,.dstAccessMask=VK_ACCESS_TRANSFER_READ_BIT,.oldLayout=last.image_layout,.newLayout=l,.srcQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.dstQueueFamilyIndex=VK_QUEUE_FAMILY_IGNORED,.image=last.create_info.image,.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}};
 vkCmdPipelineBarrier(b,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,VK_PIPELINE_STAGE_TRANSFER_BIT,0,0,0,0,0,1,&mb);
 VkBufferImageCopy cp={.imageSubresource={VK_IMAGE_ASPECT_COLOR_BIT,0,0,1},.imageExtent={width,height,1}};
 vkCmdCopyImageToBuffer(b,mb.image,l,buf,1,&cp);
 mb.srcAccessMask=VK_ACCESS_TRANSFER_READ_BIT;mb.dstAccessMask=VK_ACCESS_MEMORY_READ_BIT|VK_ACCESS_MEMORY_WRITE_BIT;
 mb.oldLayout=l;mb.newLayout=last.image_layout;
 vkCmdPipelineBarrier(b,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,0,0,0,0,0,1,&mb);
 V(vkEndCommandBuffer(b));
 VkSubmitInfo s={.sType=VK_STRUCTURE_TYPE_SUBMIT_INFO,.commandBufferCount=1,.pCommandBuffers=&b};
 lockq(0);V(vkQueueSubmit(v.queue,1,&s,VK_NULL_HANDLE));V(vkQueueWaitIdle(v.queue));unlockq(0);
 unsigned *pix;V(vkMapMemory(v.device,mem,0,bytes,0,(void**)&pix));
 unsigned hash=2166136261u,diff=0,bright=0;
 for(unsigned i=0;i<width*height;i++){unsigned c=pix[i]&0xffffff;hash=(hash^c)*16777619u;diff+=c!=(pix[0]&0xffffff);bright+=c!=0;}
 printf("SAMPLE w=%u h=%u format=%d rgb=%08x distinct_from_corner=%u lit=%u\n",width,height,fmt,hash,diff,bright);
 printf("LUMA ");
 for(unsigned y=0;y<18;y++)for(unsigned x=0;x<24;x++){
  unsigned total=0,count=0;
  for(unsigned r=y*height/18;r<(y+1)*height/18;r+=3)for(unsigned c=x*width/24;c<(x+1)*width/24;c+=3){
   unsigned pixel=pix[r*width+c];
   total+=((pixel&255)+2*((pixel>>8)&255)+((pixel>>16)&255))/4;count++;
  }
  putchar("0123456789abcdef"[(total/count)/16]);
 }
 puts("");
 vkUnmapMemory(v.device,mem);vkDestroyCommandPool(v.device,pool,0);vkDestroyBuffer(v.device,buf,0);vkFreeMemory(v.device,mem,0);
}
