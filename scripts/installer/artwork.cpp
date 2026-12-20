// Qt 6 / MSVC. Run the compiled generator in an empty output folder.
// The same sunset on both screens is a single stream seen by two devices.
#include <QtGui>
#include <cmath>
using namespace Qt;
static void shadow(QPainter &p, QRectF box, int r) {
    p.setPen(NoPen);
    for (int j=16;j>0;--j) {
        p.setBrush(QColor(8,18,53,j>7?2:4));
        p.drawRoundedRect(box.adjusted(-j*.85,5-j*.60,j*.85,5+j*.82),r+j,r+j);
    }
}
static void wallpaper(QPainter &p, QRectF box, qreal radius) {
    p.save();
    QPainterPath mask; mask.addRoundedRect(box,radius,radius);p.setClipPath(mask);
    p.translate(box.topLeft()); p.scale(box.width()/320.,box.height()/180.);
    QLinearGradient sky(95,-12,130,147);
    sky.setColorAt(0,QColor("#1247bb"));sky.setColorAt(.28,QColor("#7374ee"));
    sky.setColorAt(.51,QColor("#eb9dc5"));sky.setColorAt(.68,QColor("#ffca91"));
    sky.setColorAt(.80,QColor("#ffa379"));sky.setColorAt(1,QColor("#7583ea"));
    p.fillRect(0,0,320,180,sky);
    QRadialGradient sun(195,82,81);sun.setColorAt(0,QColor(255,250,190,212));sun.setColorAt(1,QColor(255,180,136,0));
    p.fillRect(0,0,320,180,sun);p.setPen(NoPen);p.setBrush(QColor("#fffae3"));p.drawEllipse(QPointF(195,82),14.,14.);
    QRandomGenerator rand(237);
    for (int j=0;j<60;j++) {
        p.setBrush(QColor(255,255,255,65+rand.bounded(140)));
        p.drawEllipse(QPointF(rand.bounded(320),rand.bounded(55)),.24,.24);
    }
    auto ridge=[&](const char *top, const char *bottom,std::initializer_list<QPointF> points) {
        QPainterPath line;line.moveTo(0,181);
        qreal lastX=0,lastY=0;
        for(auto xy:points) {
            for(int x=int(lastX)+1;x<xy.x();x++){
                qreal t=(x-lastX)/(xy.x()-lastX);
                line.lineTo(x,lastY+(xy.y()-lastY)*t+rand.generateDouble()*1.35+1.1*sin(x*.33));
            }
            line.lineTo(xy); lastX=xy.x(); lastY=xy.y();
        }
        line.lineTo(320,181);line.closeSubpath();
        QLinearGradient g(0,line.boundingRect().top(),0,160);g.setColorAt(0,QColor(top));g.setColorAt(1,QColor(bottom));
        p.fillPath(line,g);
    };
    ridge("#b077b2","#ffc39b",{{0,77},{67,83},{106,65},{131,82},{140,79},{182,102},{211,89},{240,98},{320,65}});
    ridge("#6d60b8","#ed91a4",{{0,84},{36,97},{71,79},{100,95},{120,93},{162,115},{193,109},{220,111},{258,83},{280,97},{320,74}});
    ridge("#4646a9","#ac7cdd",{{0,62},{33,73},{72,102},{108,108},{137,123},{174,127},{210,121},{234,117},{243,112},{320,88}});
    QLinearGradient lake(0,126,0,181); lake.setColorAt(0,QColor("#ffbfab"));lake.setColorAt(.44,QColor("#aa85dc"));lake.setColorAt(1,QColor("#4676d9"));
    p.fillRect(QRectF(0,126,320,55),lake);
    for(int i=0;i<70;i++){
        double y=rand.bounded(46);
        p.fillRect(QRectF(195+(rand.generateDouble()-.5)*(y+8)-6,y+126,rand.bounded(13)+3,.32),QColor(255,228,179,144));
    }
    ridge("#273895","#6571c8",{{0,84},{19,87},{47,105},{86,119},{152,137},{170,183},{0,184}});
    ridge("#1e2c78","#3652b2",{{0,180},{142,183},{170,157},{239,136},{263,120},{297,109},{320,95}});
    ridge("#132362","#18235d",{{0,123},{38,134},{94,161},{160,184},{229,165},{261,142},{288,145},{320,124}});
    p.restore();
}
static void desktop(QPainter &p) {
    p.setPen(NoPen);
    QLinearGradient silver(0,0,0,172);
    silver.setColorAt(0,QColor("#eceff7"));silver.setColorAt(.77,QColor("#8b93a7"));silver.setColorAt(.96,QColor("#d2d6df"));silver.setColorAt(1,QColor("#989eac"));
    p.setBrush(silver);
    p.drawPolygon(QPolygonF{{97,126},{132,126},{137,164},{153,170},{78,170},{93,164}});
    p.drawRoundedRect(76,168,78,4,2,2);
    shadow(p,{0,0,230,143},12);
    p.setBrush(QColor("#151923"));p.setPen(QPen(QColor("#80889c"),1.1));
    p.drawRoundedRect(0,0,230,143,11,11);
    p.setPen(NoPen);p.setBrush(QColor("#080d16"));p.drawRoundedRect(2,2,226,139,10,10);
    wallpaper(p,{6,6,218,131},6);
}
static void notebook(QPainter &p) {
    shadow(p,{1,3,222,138},12);p.setPen(QPen(QColor("#9299ab"),1.3));p.setBrush(QColor("#10111b"));
    p.drawRoundedRect(0,0,224,143,11,11);
    wallpaper(p,{5,5,214,132},6);
    QLinearGradient metal(0,140,0,151);metal.setColorAt(0,QColor("#f0f1f5"));metal.setColorAt(.5,QColor("#c6cbd5"));metal.setColorAt(1,QColor("#8e97a8"));
    p.setBrush(metal);p.setPen(QPen(QColor("#9ca3af"),.55));
    p.drawRoundedRect(-15,140,254,10,5,5);p.setPen(NoPen);p.setBrush(QColor("#949bad"));p.drawRoundedRect(96,140,32,3,2,2);
}
static QImage scene(bool single=false) {
    QImage img(QSize(single?280:418,232)*3,QImage::Format_ARGB32_Premultiplied);
    img.fill(transparent);QPainter p(&img);p.scale(3,3);p.setRenderHint(QPainter::Antialiasing);
    p.save();p.translate(24,17);desktop(p);p.restore();
    if (!single) {
        p.save();p.translate(194,88);p.scale(.83,.83);notebook(p);p.restore();
        p.setPen(QPen(QColor("#5187ee"),3.7,SolidLine,RoundCap));p.setBrush(NoBrush);
        for(int i=0;i<3;i++)p.drawArc(QRectF(273+i*8,64-i*7,10+i*13,10+i*13),-34*16,70*16);
    }
    return img;
}
int main(int argc, char **argv) {
    QGuiApplication app(argc,argv);
    if (!scene().save("stream.png") || !scene(true).save("display.png")) return 1;
    for (bool host:{false,true}) for(bool dark:{false,true}){
        QImage img(856,444,QImage::Format_RGB32);
        QPainter p(&img);p.setRenderHint(QPainter::Antialiasing);p.scale(2,2);
        QColor base(dark?"#202124":"#ffffff");
        p.fillRect(0,0,428,222,base);
        QRadialGradient glow(215,110,198);
        glow.setColorAt(0,dark?QColor("#373954"):QColor("#e0e9ff"));glow.setColorAt(1,base);
        p.fillRect(0,0,428,222,glow);
        p.translate(107,25);
        if(host)desktop(p);else {p.translate(-2,13); notebook(p);}
        p.end();
        if(!img.save(QString(host?"host":"client")+(dark?"-dark.bmp":".bmp")))return 2;
    }
    return 0;
}
