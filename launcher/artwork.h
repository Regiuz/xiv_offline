#pragma once
#include <gl/GL.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <vector>
#include <cmath>
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "../deps/stb/stb_image.h"

namespace artwork {
inline GLuint load(const wchar_t* path) {
    std::ifstream file(std::filesystem::path(path),std::ios::binary|std::ios::ate);
    auto length=file.tellg();
    if(length<=0||length>32*1024*1024)return 0;
    std::vector<unsigned char> data(static_cast<size_t>(length));
    if(!file.seekg(0).read(reinterpret_cast<char*>(data.data()),data.size()))return 0;
    int w=0,h=0;
    std::unique_ptr<stbi_uc,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(data.data(),int(data.size()),&w,&h,nullptr,4),stbi_image_free);
    if(!pixels)return 0;
    glGetError();
    GLuint texture=0;
    glGenTextures(1,&texture);
    glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,pixels.get());
    if(glGetError()!=GL_NO_ERROR){glDeleteTextures(1,&texture);return 0;}
    return texture;
}
inline void paint(int w,int h,GLuint texture,bool home) {
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glViewport(0,0,w,h);
    glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();glOrtho(0,1080,704,0,-1,1);
    glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);glColor3ub(14,22,39);glRectf(0,0,1080,704);
    if(texture) {
        float bottom=home?470.f:654.f;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,texture);
        glColor3ub(255,255,255);glBegin(GL_QUADS);
        glTexCoord2f(0,0);glVertex2f(0,68);glTexCoord2f(1,0);glVertex2f(1080,68);
        glTexCoord2f(1,1);glVertex2f(1080,bottom);glTexCoord2f(0,1);glVertex2f(0,bottom);
        glEnd();glDisable(GL_TEXTURE_2D);
    }
    auto shade=[](float y,float end,int a,int b) {
        glBegin(GL_QUADS);glColor4ub(14,22,39,a);glVertex2f(0,y);glVertex2f(1080,y);
        glColor4ub(14,22,39,b);glVertex2f(1080,end);glVertex2f(0,end);glEnd();
    };
    if(home)shade(362,470,0,255);
    else {shade(68,260,55,125);shade(260,654,125,236);}
    glColor3ub(49,69,93);glRectf(0,67,1080,68);
    glColor3ub(44,61,83);glRectf(0,654,1080,655);
    glColor3ub(10,17,31);glRectf(0,655,1080,704);
    glPopMatrix();glMatrixMode(GL_PROJECTION);glPopMatrix();glMatrixMode(GL_MODELVIEW);glPopAttrib();
}
}
