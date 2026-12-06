// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
/* One convex, vertically shaded SDL mesh per layer. Shared with the host renderer. */
#include <SDL.h>
static inline SDL_Color zg_sdl_color(unsigned c){
  return (SDL_Color){(Uint8)c,(Uint8)(c>>8),(Uint8)(c>>16),(Uint8)(c>>24)};
}
static inline SDL_Color zg_sdl_mix(SDL_Color a,SDL_Color b,float t){
  return (SDL_Color){a.r+(b.r-a.r)*t,a.g+(b.g-a.g)*t,a.b+(b.b-a.b)*t,a.a+(b.a-a.a)*t};
}
static inline int zg_draw_rounded(SDL_Renderer *renderer,float x,float y,float w,float h,float r,unsigned top,unsigned bottom){
  if(!renderer||w<=0||h<=0)return 0;
  if(r<0)r=0;
  if(r>w*.5f)r=w*.5f;
  if(r>h*.5f)r=h*.5f;
  const SDL_Color a=zg_sdl_color(top),b=zg_sdl_color(bottom);
  if(r<1){
    const SDL_Vertex v[]={{{x,y},a,{0}},{{x+w,y},a,{0}},{{x+w,y+h},b,{0}},{{x,y+h},b,{0}}};
    const int indices[]={0,1,2,0,2,3};
    return SDL_RenderGeometry(renderer,NULL,v,4,indices,6);
  }
  /* Four six-point arcs; use constants rather than trig per widget. */
  static const float arc[][2]={{0,-1},{.309017f,-.951057f},{.587785f,-.809017f},
                              {.809017f,-.587785f},{.951057f,-.309017f},{1,0}};
  SDL_Vertex v[25]={0};int idx[72];
  v[0]=(SDL_Vertex){{x+w*.5f,y+h*.5f},zg_sdl_mix(a,b,.5f),{0}};
  for(int corner=0;corner<4;corner++){
    const float cx=x+(corner==0||corner==1?w-r:r),cy=y+(corner==1||corner==2?h-r:r);
    for(int k=0;k<6;k++){
      const int i=corner*6+k;
      const float u=arc[k][0],q=arc[k][1];
      const float ax=cx+r*(corner==0?u:corner==1?-q:corner==2?-u:q);
      const float ay=cy+r*(corner==0?q:corner==1?u:corner==2?-q:-u);
      v[1+i]=(SDL_Vertex){{ax,ay},zg_sdl_mix(a,b,(ay-y)/h),{0}};
      idx[i*3]=0;idx[i*3+1]=1+i;idx[i*3+2]=1+(i+1)%24;
    }
  }
  return SDL_RenderGeometry(renderer,NULL,v,25,idx,72);
}
