#pragma once
#include <gl/GL.h>
#include <random>
#include <cmath>

namespace landscape {
inline void color(unsigned c) { glColor3ub(c >> 16, c >> 8, c); }
inline void rect(float l, float t, float r, float b, unsigned c) {
    color(c); glRectf(l,t,r,b);
}
inline void triangle(float x,float y,float a,float b,float u,float v,unsigned c) {
    color(c); glBegin(GL_TRIANGLES); glVertex2f(x,y); glVertex2f(a,b); glVertex2f(u,v); glEnd();
}
inline void spire(float x, float y, float s, unsigned c) {
    float w=15*s;
    rect(x-w,y,x+w,610,c);
    rect(x-w-3,y,x+w+3,y+4,0x8298ab);
    triangle(x-w,y,x,y-118*s,x+w,y,c);
    triangle(x-w,y,x,y-118*s,x-6*s,y,0x91aec1);
    for(int k=-1;k<=1;k++) {
        float a=x+k*8*s;
        rect(a-s,y+20*s,a+s,y+38*s,0xf5c584);
        triangle(a-2*s,y+20*s,a,y+13*s,a+2*s,y+20*s,0xffdb94);
    }
    for(int k:{-1,1}) {
        float a=x+k*w;
        rect(a-3*s,y-9*s,a+3*s,610,0x243b52);
        triangle(a-4*s,y-9*s,a,y-39*s,a+4*s,y-9*s,c);
    }
}
inline void draw(int width,int height) {
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glDisable(GL_TEXTURE_2D); glDisable(GL_STENCIL_TEST); glDisable(GL_SCISSOR_TEST);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glPushMatrix(); glScalef(width/960.f,height/620.f,1);
    glBegin(GL_QUADS);
    color(0x10223e); glVertex2i(0,0);glVertex2i(960,0);
    color(0xb7d8e6); glVertex2i(960,500);glVertex2i(0,500);glEnd();
    for(float r:{220.f,154.f,105.f,72.f}) {
        glBegin(GL_TRIANGLE_FAN);glColor4ub(239,249,250,120);glVertex2f(716,220);
        glColor4ub(233,250,255,r==72?170:0);
        for(int i=0;i<=120;i++){float a=i*6.283185f/120;glVertex2f(716+cosf(a)*r,220+sinf(a)*r);}
        glEnd();
    }
    std::mt19937 rng(254);
    for(int layer=0;layer<3;layer++){
        for(int i=-100;i<1100;i+=68){
            float y=206+layer*85+rng()%127, x=i+50.f;
            triangle(x-235,596,x,y,x+228,596,layer==0?0x7892ad:layer==1?0x4e6d8b:0x274159);
            triangle(x,y,x-235,596,x-38,y+100,layer==0?0xd4e7ef:layer==1?0xa2bdce:0x4e708a);
        }
    }
    for(int i=460;i<1040;i+=35)spire(float(i),384+rng()%66,0.42f,0x39536b);
    spire(619,340,.8f,0x314961);spire(767,309,1.42f,0x20374e);
    spire(722,339,.76f,0x233d55);spire(811,338,.83f,0x243d56);
    spire(902,358,1.14f,0x1b344c);
    rect(490,415,960,445,0x142a40);
    rect(490,414,960,418,0xaec7d4);
    for(int i=503;i<980;i+=79){
        rect(i,438,i+12,620,0x142a40);
        triangle(i,440,i,490,i+40,440,0x142a40);
        triangle(i+12,440,i+12,490,i-28,440,0x142a40);
    }
    for(int i=0;i<320;i++){
        float x=float(rng()%960),y=float(rng()%620),r=0.6f+(rng()%14)/10.f;
        glColor4ub(238,250,255,50+rng()%140);glRectf(x,y,x+r,y+r);
    }
    glBegin(GL_QUADS);
    glColor4ub(7,18,33,255);glVertex2i(0,0);glVertex2i(0,620);
    glColor4ub(7,18,33,0);glVertex2i(730,620);glVertex2i(730,0);
    glColor4ub(7,18,33,0);glVertex2i(0,400);glVertex2i(960,400);
    glColor4ub(7,18,33,245);glVertex2i(960,620);glVertex2i(0,620);
    glEnd();glPopMatrix();glPopAttrib();
}
}
