#pragma once
#include <QImage>
#include <algorithm>
namespace gsw::pointqa {
inline int redPixels(const QImage &im){int n=0;
  for(int y=im.height()/5;y<im.height()*4/5;++y)for(int x=im.width()/6;x<im.width()*5/6;++x){
    auto c=im.pixel(x,y);n+=qRed(c)>105&&qRed(c)>qGreen(c)*2&&qRed(c)>qBlue(c)*2;}return n;}
inline bool graySamples(const QImage &rgb,const QImage &gray){
  if(rgb.isNull()||gray.size()!=rgb.size())return false;int selected=0,achromatic=0,low=0,high=0;
  for(int y=rgb.height()/5;y<rgb.height()*4/5;++y)for(int x=rgb.width()/6;x<rgb.width()*5/6;++x){
    auto a=rgb.pixel(x,y),b=gray.pixel(x,y);if(!(qRed(a)>105&&qRed(a)>qGreen(a)*2&&qRed(a)>qBlue(a)*2))continue;++selected;
    if(std::max({qRed(b),qGreen(b),qBlue(b)})-std::min({qRed(b),qGreen(b),qBlue(b)})<55){++achromatic;low+=qGreen(b)<100;high+=qGreen(b)>130;}}
  return selected>65&&achromatic>selected*.50&&low>5&&high>5;
}
} // namespace gsw::pointqa
