# SPDX-License-Identifier: MIT
import math,struct

def packed_pose(data,rest):
 n=len(rest);u=lambda at:struct.unpack_from('<I',data,at)[0];h=lambda at:struct.unpack_from('<h',data,at)[0];b=lambda at:struct.unpack_from('<b',data,at)[0]
 table=0x1c+4*(data[0x10]+data[0x13]);frame=u(0x1c)&0xfffffff;stream=frame+4;places=u(table);wide=stream+(places&1023);small=stream+((places>>10)&2047);ten=stream;shift=22
 signs=stream+(places>>21);pose={}
 for joint in range(n):
  xyz=[]
  for k in range(3):
   v=h(table+4+joint*6+k*2);mode=v&3
   if mode==1:v+=b(small)*4;small+=1
   elif mode==2:
    word=(u(ten)<<shift)&0xffffffff;delta=(word if word<0x80000000 else word-0x100000000)>>22;v+=delta*4;shift-=10
    if shift<=0:shift=22;ten+=4
   elif mode==3:v=h(wide);wide+=2
   v=((v+32768)%65536)-32768;xyz.append(v)
  w=min(int(math.sqrt(max(0,1-sum((v/32768)**2 for v in xyz)))*32768),32767)
  if (data[signs+joint//8]>>(joint%8))&1:w=-w
  q=[-v/32768 for v in xyz]+[w/32768];length=math.sqrt(sum(v*v for v in q));pose[joint,'rotation']=tuple(v/length for v in q);pose[joint,'translation']=rest[joint];pose[joint,'scale']=(1,1,1)
 counts=table+6*n;scales,moves=data[counts+4:counts+6];at=signs+(n+7)//8;rec=counts+6
 for r in range(scales+moves):
  control=data[at];at+=1;values=[]
  for k in range(3):
   v=h(rec+2*k);mode=(control>>(2*k))&3
   if mode==1:v+=b(at)*4;at+=1
   elif mode==2:v=h(at);at+=2
   values.append(v)
  joint=data[rec+6];flags=data[rec+7];rec+=8
  if r<scales:
   assert not flags&0x7f
   pose[joint,'scale']=tuple(v/4096 for v in values)
  else:pose[joint,'translation']=tuple(v/1024 for v in values)
 return pose
