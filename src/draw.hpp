#pragma once
#include <objidl.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <string>
namespace ui {
using namespace Gdiplus;
using std::wstring;
constexpr ARGB bg=0xff15191d, bar=0xff191e23, ink=0xffeff3f5, dim=0xffa4afb9,
    line=0xff414c54, mint=0xffa1f7bd, hover=0xff303940, orange=0xffffc183;
struct Canvas {
    Graphics& g;
    Canvas(Graphics& gfx, float scale):g(gfx){
        g.ScaleTransform(scale,scale);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    }
    void stroke(ARGB c,float x,float y,float a,float b,float size=1.5f){
        Pen pen(c,size); pen.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
        g.DrawLine(&pen,x,y,a,b);
    }
    void dot(ARGB c,float x,float y,float r){
        SolidBrush brush(c);g.FillEllipse(&brush,x-r,y-r,r*2,r*2);
    }
    void text(const wstring& s,float x,float y,float w,float size,ARGB color,
              int align=0,const wchar_t* name=L"Segoe UI"){
        if(w<=1 || s.empty())return;
        Font font(name,size,FontStyleRegular,UnitPixel);
        SolidBrush b(color);
        StringFormat fmt;
        fmt.SetAlignment(StringAlignment(align));
        fmt.SetLineAlignment(StringAlignmentCenter);
        fmt.SetFormatFlags(StringFormatFlagsNoWrap);
        fmt.SetTrimming(StringTrimmingEllipsisCharacter);
        g.DrawString(s.c_str(),-1,&font,RectF(x,y-1.0f*size,w,2.0f*size),&fmt,&b);
    }
    void glyph(wchar_t sym,float x,float y,ARGB color=ink,float size=16){
        text(wstring(1,sym),x-20,y,40,size,color,1,L"Segoe MDL2 Assets");
    }
    void logo(float x,float y,float s=1){
        for(int h:{3,7,10,5,2}){
            stroke(mint,x,y-h*s,x,y+h*s,2.8f*s); x+=5*s;
        }
    }
    void triangle(ARGB color,float cx,float cy,float r){
        PointF p[3]={{cx-r*.57f,cy-r*.88f},{cx+r*.89f,cy},{cx-r*.57f,cy+r*.88f}};
        SolidBrush brush(color);g.FillPolygon(&brush,p,3);
        Pen pen(color,2.4f); pen.SetLineJoin(LineJoinRound);g.DrawPolygon(&pen,p,3);
    }
    void play(float cx,float cy,bool playing,bool hot,float size=22){
        dot(hot?0xffcdfddd:mint,cx,cy,size);
        if(playing){
            stroke(bg,cx-3.5f,cy-6,cx-3.5f,cy+6,3.8f);
            stroke(bg,cx+3.5f,cy-6,cx+3.5f,cy+6,3.8f);
        } else triangle(bg,cx,cy,8);
    }
    void welcome(float w,float h,bool hot,const wstring& msg){
        float cx=w/2,y=h*.36f;
        for(int i=-47;i<=47;i++){
            int n=std::abs(i);
            if(n<11)continue;
            float t=float(n-11)/36, x=cx+i*4.3f;
            float r=2+(1-t)*(.53f+.47f*cosf(.46f*i+1.1f))*(17+12*cosf(.77f*i));
            ARGB c=Color::MakeARGB(BYTE(240-190*t),130,222,170);
            stroke(c,x,y-r,x,y+r,2.f);
        }
        dot(0xff263a32,cx,y,38); dot(hot?0xffc8ffda:mint,cx,y,30);
        triangle(bg,cx,y,12);
        text(msg.empty()?L"Obre un fitxer":msg,12,y+68,w-24,20,msg.empty()?ink:orange,1,L"Segoe UI Semibold");
        if(msg!=L"Obrint…")
            text(msg.empty()?L"Arrossega-hi àudio o vídeo   ·   Ctrl + O":L"Tria un altre fitxer   ·   Ctrl + O",12,y+99,w-24,14,dim,1);
    }
};
}
