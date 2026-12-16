#pragma once
#include <gl/GL.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <vector>
#include <cmath>

namespace artwork {
using Microsoft::WRL::ComPtr;

inline GLuint load(const wchar_t* path) {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> image;
    UINT w=0,h=0;
    if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
       FAILED(factory->CreateDecoderFromFilename(path,nullptr,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder)) ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(factory->CreateFormatConverter(&image)) ||
       FAILED(image->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)) ||
       FAILED(image->GetSize(&w,&h)) || !w || !h || w>8192 || h>8192) return 0;
    std::vector<BYTE> pixels(w*h*4);
    if(FAILED(image->CopyPixels(nullptr,4*w,UINT(pixels.size()),pixels.data())))return 0;
    GLuint texture=0;
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
    return texture;
}
inline void paint(int w,int h,GLuint texture,bool home,int page) {
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glViewport(0,0,w,h);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,1080,704,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);glColor3ub(14,22,39);glRectf(0,0,1080,704);
    if(texture) {
        float bottom=home?459.f:663.f;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        glColor3ub(255,255,255);glBegin(GL_QUADS);
        glTexCoord2f(0,0);glVertex2f(0,57);glTexCoord2f(1,0);glVertex2f(1080,57);
        glTexCoord2f(1,1);glVertex2f(1080,bottom);glTexCoord2f(0,1);glVertex2f(0,bottom);
        glEnd();glDisable(GL_TEXTURE_2D);
    }
    auto shade=[](float y,float end,int a,int b) {
        glBegin(GL_QUADS);glColor4ub(14,22,39,a);glVertex2f(0,y);glVertex2f(1080,y);
        glColor4ub(14,22,39,b);glVertex2f(1080,end);glVertex2f(0,end);glEnd();
    };
    if(home)shade(355,459,0,255);
    else {shade(57,260,35,135);shade(260,604,135,238);}
    glColor3ub(98,126,150);glRectf(0,56,1080,57);
    glColor3ub(20,30,51);glRectf(0,602,1080,665);
    glColor3ub(56,74,98);glRectf(0,602,1080,603);
    for(int i=0;i<5;++i){
        float x=40+i*200;
        if(i==page){
            glColor3ub(36,56,82);glRectf(x,603,x+200,664);
            glColor3ub(153,205,225);glRectf(x,602,x+200,604);
        }
        if(i){glColor3ub(57,74,96);glRectf(x,620,x+1,648);}
    }
    glColor3ub(10,17,31);glRectf(0,665,1080,704);
    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopAttrib();
}
}
