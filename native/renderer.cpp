// SPDX-License-Identifier: MIT
#include "renderer.h"
#include <QColorSpace>
#include <QJsonArray>
#include <QFontDatabase>
#include <QFontInfo>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QPainter>
#include <QThread>
#include <QCoreApplication>
#include <atomic>
#include <cmath>
#include <QTextBoundaryFinder>
#include <QRegularExpression>
namespace {
[[noreturn]] void fail(const char *message) { throw std::runtime_error(message); }
void checkSize(const QSize &size) {
    if(size.width()<=0 || size.height()<=0 || size.width()>16384 || size.height()>16384)
        fail("Invalid image dimensions (maximum 16384 pixels per side).");
}
int characters(const QString &s) { return s.toUcs4().size(); }
bool printable(const QString &s) {
    for(char32_t c:s.toUcs4()) {
        const auto cat=QChar::category(c);
        if(c!=U' ' && (cat==QChar::Separator_Space || cat==QChar::Separator_Line || cat==QChar::Separator_Paragraph)) return false;
        if(cat==QChar::Other_Control || cat==QChar::Other_Format || cat==QChar::Other_Surrogate || cat==QChar::Other_NotAssigned) return false;
    }
    return true;
}
void validate(const QJsonObject &q) {
    if(!q.value("text").isString() || (q.contains("reference") && !q.value("reference").isString()))
        fail("Quote text and reference must be text.");
    if(q.contains("translation") && !q.value("translation").isString()) fail("Version / edition must be text.");
    if(q.contains("dropcap") && !q.value("dropcap").isBool()) fail("Drop cap option must be true or false.");
    const auto text=q.value("text").toString(), ref=q.value("reference").toString(), version=q.value("translation").toString();
    if(text.trimmed().isEmpty() || characters(text)>1800 || characters(ref)>120)
        fail("Use 1-1800 characters of quote text and at most 120 for the reference.");
    if(characters(version)>40 || !printable(version)) fail("Version / edition must be one printable line, up to 40 characters, or blank.");
    for(auto c:(text+ref)) if(c.unicode()<32 && c!='\n' && c!='\t') fail("Quote contains unsupported control characters.");
}
void checkStyle(const QString &style) {
    if(style!="devout-gold" && style!="devout-monochrome" && style!="devout-storm") fail("Unknown Devout quote style.");
}
struct Profile {
    double width, minTop, fadeStart, fadeEnd, shift;
    bool italic;
    QColor background, accent, ink, muted;
};
Profile profile(const QString &style) {
    checkStyle(style);
    if(style=="devout-gold") return {.39,.28,.32,.71,0,false,QColor("#0C1727"),QColor("#E9C878"),QColor("#FFF5DD"),QColor("#9CAFBF")};
    const bool storm=style=="devout-storm";
    return {storm?.39:.32,storm?.24:.28,storm?.32:.26,storm?.71:.49,storm?.28:0,true,QColor("#090909"),QColor("#E2E2E2"),QColor("#F4F4F4"),QColor("#969696")};
}
QFont fontAt(const QString &family,int pixels,bool italic=false) {
    QFont f(family); f.setPixelSize(pixels); f.setItalic(italic); f.setWeight(QFont::Normal); return f;
}
QRectF inkBox(const QString &text,const QFont &font) {
    QPainterPath path; path.addText(QPointF(0,0),font,text); return path.boundingRect();
}
struct Flow { QStringList lines; QList<int> offsets; };
Flow flow(const QString &text,const QFont &font,int width,int indent=0) {
    Flow result;
    const QFontMetricsF metrics(font);
    auto offset=[&]() { return result.lines.size()<2 ? indent : 0; };
    auto limit=[&]() { return width-offset()-16; };
    auto emitLine=[&](const QString &line) { result.offsets.append(offset()); result.lines.append(line); };
    for(const auto &paragraph:text.split('\n',Qt::KeepEmptyParts)) {
        QString line;
        for(const auto &word:paragraph.split(QRegularExpression("\\s+"),Qt::SkipEmptyParts)) {
            if(!line.isEmpty()) {
                if(metrics.horizontalAdvance(line+' '+word)<=limit()) { line+=' '+word; continue; }
                emitLine(line); line.clear();
            }
            QTextBoundaryFinder boundaries(QTextBoundaryFinder::Grapheme,word);
            int from=0, end;
            while((end=boundaries.toNextBoundary())!=-1) {
                const QString glyph=word.mid(from,end-from); from=end;
                if(!line.isEmpty() && metrics.horizontalAdvance(line+glyph)>limit()) { emitLine(line); line.clear(); }
                if(metrics.horizontalAdvance(glyph)>limit()) fail("A quote glyph cannot fit within the reading column.");
                line+=glyph;
            }
        }
        emitLine(line);
    }
    return result;
}
std::atomic_bool fontsReady{false};
QJsonObject initial(const QString &text,const QFont &body,int step,int width) {
    if(body.pixelSize()<60) return {};
    static const QRegularExpression pattern(QString::fromUtf8("^([\\s\"'“‘«(\\[]*)([A-Za-z])"),QRegularExpression::UseUnicodePropertiesOption);
    const auto match=pattern.match(text); if(!match.hasMatch()) return {};
    const QString prefix=match.captured(1), ch=match.captured(2);
    QString display; for(auto c:prefix) if(!c.isSpace()) display+=c;
    const double target=step+inkBox("H",body).height();
    QFont cap=fontAt("Cinzel Decorative",body.pixelSize()*4);
    auto box=inkBox(ch,cap);
    if(box.height()<=0) fail("Ornamental font has no initial glyph.");
    cap.setPixelSize(qMax(1,qRound(cap.pixelSize()*target/box.height())));
    box=inkBox(ch,cap);
    const double prefixWidth=QFontMetricsF(body).horizontalAdvance(display);
    const int indent=std::ceil(prefixWidth+box.width()+body.pixelSize()*.22);
    if(indent>width*.60) return {};
    return {{"char",ch},{"prefix",prefix},{"display_prefix",display},{"prefix_width",prefixWidth},
        {"font_pixels",cap.pixelSize()},{"font_family",cap.family()},{"left",box.left()},{"top",box.top()},
        {"width",box.width()},{"height",box.height()},{"target_height",target},{"rows",2},{"indent",indent},{"rest",text.mid(match.capturedEnd())}};
}
struct Layout {
    int x,y,width,height,bottom,step,refStep,gap,bodyHeight;
    QFont body,ref;
    Flow bodyFlow;
    QStringList refs;
    QString attribution;
    QJsonObject cap;
};
Layout measuredLayout(const QSize &size,const QJsonObject &quote,const QString &style) {
    checkSize(size); const auto p=profile(style); validate(quote);
    if(!fontsReady.load(std::memory_order_acquire)) fail("Initialize renderer fonts before rendering.");
    Layout l; const int w=size.width(), h=size.height();
    l.x=qRound(w*96./3840); l.width=qRound(w*p.width);
    l.ref=fontAt("Liberation Sans",qMax(18,qRound(w*23./3840)));
    QStringList labels;
    for(const auto &key:{QString("reference"),QString("translation")}) if(!quote.value(key).toString().isEmpty()) labels.append(quote.value(key).toString());
    l.attribution=labels.join(" / ");
    l.refs=l.attribution.isEmpty() ? QStringList{} : flow(l.attribution,l.ref,l.width).lines;
    l.refStep=qRound(l.ref.pixelSize()*1.55);
    for(int pixels=qRound(w*84./3840); pixels>=qMax(24,qRound(w*42./3840)); pixels-=2) {
        l.body=fontAt("Liberation Serif",pixels,p.italic);
        l.step=qRound(pixels*1.22);
        const QString text=quote.value("text").toString();
        l.cap=quote.value("dropcap").toBool(true)?initial(text,l.body,l.step,l.width):QJsonObject{};
        l.bodyFlow=flow(l.cap.isEmpty()?text:l.cap.value("rest").toString(),l.body,l.width,l.cap.value("indent").toInt());
        l.bodyHeight=qMax(int(l.bodyFlow.lines.size()*l.step),qCeil(l.cap.value("height").toDouble()));
        l.gap=l.refs.isEmpty()?0:qRound(h*60./2160);
        l.height=l.bodyHeight+l.gap+l.refs.size()*l.refStep;
        l.y=qMin(qRound(h*944./2160),qRound(h*.845)-l.height);
        l.bottom=l.y+l.height;
        if(l.y>=qRound(h*p.minTop)) return l;
    }
    fail("Quote is too long to fit readably with Devout styling. Please shorten it.");
}
void textTop(QPainter &painter,const QString &text,double x,double y,const QFont &font,const QColor &color) {
    painter.setFont(font); painter.setPen(color);
    painter.drawText(QPointF(x,y-inkBox(text,font).top()),text);
}
void tracked(QPainter &painter,const QString &text,double x,double y,const QFont &font,double spacing,const QColor &color) {
    painter.setFont(font); painter.setPen(color);
    const double baseline=y-inkBox("H",font).top();
    const QFontMetricsF metrics(font);
    for(char32_t ch:text.toUcs4()) {
        const QString glyph=QString::fromUcs4(&ch,1);
        painter.drawText(QPointF(qRound(x),baseline),glyph);
        x+=metrics.horizontalAdvance(glyph)+spacing;
    }
}
QJsonObject metadata(const Layout &l) {
    QJsonArray offsets; for(int x:l.bodyFlow.offsets) offsets.append(x);
    return {{"x",l.x},{"y",l.y},{"width",l.width},{"height",l.height},{"bottom",l.bottom},
        {"font_pixels",l.body.pixelSize()},{"font_family",l.body.family()},{"italic",l.body.italic()},
        {"ref_font_pixels",l.ref.pixelSize()},{"step",l.step},{"ref_step",l.refStep},{"gap",l.gap},{"body_height",l.bodyHeight},
        {"lines",QJsonArray::fromStringList(l.bodyFlow.lines)},{"refs",QJsonArray::fromStringList(l.refs)},
        {"attribution",l.attribution},{"line_offsets",offsets},{"dropcap",l.cap.isEmpty()?QJsonValue(QJsonValue::Null):QJsonValue(l.cap)}};
}
}
namespace Devout {
QString QuoteRenderer::defaultFooter() { return QStringLiteral("TO GOD BE THE GLORY"); }
QStringList QuoteRenderer::footerPresets() {
    return {defaultFooter(),"SOLI DEO GLORIA","WALK BY FAITH","The way. The truth. The life.","BE STILL AND KNOW","CHRIST IS OUR HOPE"};
}
void QuoteRenderer::validateFooter(const QString &text,const QSize &size) {
    checkSize(size);
    if(characters(text)>80 || !printable(text)) fail("Footer must be one printable line, up to 80 characters, or blank.");
    const QFontMetricsF metrics(fontAt("Liberation Sans",qMax(12,qRound(size.width()*19./3840))));
    double width=0;
    for(char32_t ch:text.toUcs4()) width+=metrics.horizontalAdvance(QString::fromUcs4(&ch,1));
    width+=qMax(0,characters(text)-1)*size.width()*5./3840;
    if(width>qRound(size.width()*.29)-16) fail("Footer is too long to fit on one line. Please shorten it.");
}
void QuoteRenderer::initializeFonts() {
    if(!QCoreApplication::instance() || QThread::currentThread()!=QCoreApplication::instance()->thread())
        fail("Initialize renderer fonts on the GUI thread before rendering.");
    if(fontsReady.load(std::memory_order_acquire)) return;
    const int id=QFontDatabase::addApplicationFont(":/devout/fonts/CinzelDecorative-Regular.ttf");
    if(id<0 || !QFontDatabase::applicationFontFamilies(id).contains("Cinzel Decorative")) fail("Embedded ornamental font is unavailable.");
    for(const auto &family : {QString("Liberation Serif"),QString("Liberation Sans")})
        if(!QFontDatabase::families().contains(family)) fail("Required Liberation fonts are unavailable.");
    fontsReady.store(true,std::memory_order_release);
}
QJsonObject QuoteRenderer::layout(const QSize &size,const QJsonObject &quote,const QString &style) {
    return metadata(measuredLayout(size,quote,style));
}
QImage QuoteRenderer::render(const QImage &source,const QJsonObject &quote,const QString &style,const QString &footer,const QSize &target) {
    checkSize(source.size());
    if(source.isNull()) fail("Source image is unavailable.");
    if(quote.isEmpty()) return source;
    // Frame the clean photograph first; desktop crop-to-fill must never crop text.
    if(target != QSize()) {
        checkSize(target);
        if(target != source.size()) {
            const auto expanded=source.size().scaled(target,Qt::KeepAspectRatioByExpanding);
            if(expanded.width()>16384 || expanded.height()>16384)
                fail("Framed photograph exceeds supported dimensions.");
            const auto scaled=source.scaled(target,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);
            const auto framed=scaled.copy((scaled.width()-target.width())/2,
                                          (scaled.height()-target.height())/2,
                                          target.width(),target.height());
            return render(framed,quote,style,footer);
        }
    }
    const auto l=measuredLayout(source.size(),quote,style);
    validateFooter(footer,source.size());
    const auto p=profile(style);
    const int w=source.width(),h=source.height(),shift=qRound(w*p.shift);
    const double sx=w/3840.,sy=h/2160.;
    const QImage photo=source.convertToFormat(QImage::Format_RGB32);
    QImage result(source.size(),QImage::Format_RGB32);
    if(result.isNull()) fail("Cannot allocate the rendered image.");
    result.setColorSpace(source.colorSpace());
    QList<int> alphas; alphas.reserve(w);
    for(int x=0;x<w;++x) {
        const double t=qBound(0.,(x-w*p.fadeStart)/(w*(p.fadeEnd-p.fadeStart)),1.);
        alphas.append(qRound(255*(1-t*t*(3-2*t))));
    }
    for(int y=0;y<h;++y) {
        const auto src=reinterpret_cast<const QRgb *>(photo.constScanLine(y));
        auto dst=reinterpret_cast<QRgb *>(result.scanLine(y));
        for(int x=0;x<w;++x) {
            const QRgb pixel=x>=shift?src[x-shift]:p.background.rgb();
            const int a=alphas[x], b=255-a;
            dst[x]=qRgb((p.background.red()*a+qRed(pixel)*b+127)/255,
                        (p.background.green()*a+qGreen(pixel)*b+127)/255,
                        (p.background.blue()*a+qBlue(pixel)*b+127)/255);
        }
    }
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.setPen(QPen(p.accent,qMax(1,qRound(3*sx))));
    painter.drawLine(QPointF(108*sx,348*sy),QPointF(108*sx,402*sy));
    painter.drawLine(QPointF(90*sx,366*sy),QPointF(126*sx,366*sy));
    tracked(painter,"DEVOUT",159*sx,359*sy,fontAt("Liberation Sans",qMax(12,qRound(24*sx))),10*sx,p.accent);
    if(!l.cap.isEmpty()) {
        textTop(painter,l.cap.value("display_prefix").toString(),l.x,l.y,l.body,p.ink);
        const QFont cap=fontAt("Cinzel Decorative",l.cap.value("font_pixels").toInt());
        painter.setFont(cap); painter.setPen(p.accent);
        painter.drawText(QPointF(l.x+l.cap.value("prefix_width").toDouble()-l.cap.value("left").toDouble(),l.y-l.cap.value("top").toDouble()),l.cap.value("char").toString());
    }
    for(qsizetype i=0;i<l.bodyFlow.lines.size();++i)
        textTop(painter,l.bodyFlow.lines[i],l.x+l.bodyFlow.offsets[i],l.y+i*l.step,l.body,p.ink);
    for(qsizetype i=0;i<l.refs.size();++i)
        textTop(painter,l.refs[i],l.x,l.y+l.bodyHeight+l.gap+i*l.refStep,l.ref,p.accent);
    tracked(painter,footer,99*sx,1920*sy,fontAt("Liberation Sans",qMax(12,qRound(19*sx))),5*sx,p.muted);
    painter.end();
    return result;
}
}
