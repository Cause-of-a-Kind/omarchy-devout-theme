// SPDX-License-Identifier: MIT
#include "renderer.h"
#include <QtTest>
#include <QGuiApplication>
#include <QJsonArray>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPainterPath>
#include <QPainter>
#include <QFile>
#include <QDir>
#include <QCryptographicHash>
#include <QJsonDocument>
#include <future>
using Devout::QuoteRenderer;
class RendererTests : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() { QuoteRenderer::initializeFonts(); }
    void embedsOrnamentalFont() {
        QVERIFY(QFontDatabase::families().contains("Cinzel Decorative"));
        QuoteRenderer::initializeFonts();
    }
    void rejectsInvalidQuoteFields() {
        QJsonObject valid{{"text","Generated fixture words"},{"reference",""}};
        auto rejected=[](const QJsonObject &q) {
            try { QuoteRenderer::layout({3840,2160},q,"devout-gold"); return false; }
            catch(const std::runtime_error &e) { return !QString::fromUtf8(e.what()).contains("PRIVATE_SENTINEL"); }
        };
        QVERIFY(rejected({}));
        for(const QString &key : {QString("text"),QString("reference"),QString("translation"),QString("dropcap")}) {
            for(const QJsonValue &value : {QJsonValue(),QJsonValue(12),QJsonValue(QJsonArray{}),QJsonValue(QJsonObject{})}) {
                auto q=valid; q[key]=value; QVERIFY(rejected(q));
            }
        }
        for(const QString &text : {QString(""),QString(" \n\t"),QString(1801,'x'),QString("PRIVATE_SENTINEL\r"),QString("a\x01")}) {
            auto q=valid; q["text"]=text; QVERIFY(rejected(q));
        }
        auto q=valid; q["dropcap"]="false"; QVERIFY(rejected(q));
        q=valid; q["reference"]=QString(121,'r'); QVERIFY(rejected(q));
        q=valid; q["translation"]=QString(41,'v'); QVERIFY(rejected(q));
        q=valid; q["translation"]="label\n"; QVERIFY(rejected(q));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, QuoteRenderer::layout({3840,2160},valid,"unknown"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, QuoteRenderer::layout({0,2160},valid,"devout-gold"));
        QVERIFY(!QuoteRenderer::layout({3840,2160},valid,"devout-gold").isEmpty());
    }
    void measuredBodyLayout() {
        const QJsonObject q{{"text","Generated fixture words, for a measured multiline quotation.\nSecond paragraph."},{"reference","Fixture 1:2"},{"translation","My notation"},{"dropcap",false}};
        for(const QString &style : {QString("devout-gold"),QString("devout-monochrome"),QString("devout-storm")}) {
            auto l=QuoteRenderer::layout({3840,2160},q,style);
            QCOMPARE(l["x"].toInt(),96);
            QCOMPARE(l["font_pixels"].toInt(),84);
            QCOMPARE(l["font_family"].toString(),QString("Liberation Serif"));
            QCOMPARE(l["italic"].toBool(),style!="devout-gold");
            QCOMPARE(l["width"].toInt(),qRound(3840*(style=="devout-monochrome"?.32:.39)));
            QVERIFY(l["bottom"].toInt()<=qRound(2160*.845));
            QVERIFY(l["y"].toInt()>=qRound(2160*(style=="devout-storm"?.24:.28)));
            QCOMPARE(l["attribution"].toString(),QString("Fixture 1:2 / My notation"));
            QCOMPARE(l["line_offsets"].toArray().size(),l["lines"].toArray().size());
            QVERIFY(l["dropcap"].isNull());
            QFont f("Liberation Serif"); f.setPixelSize(84); f.setItalic(style!="devout-gold");
            for(const auto &line:l["lines"].toArray()) QVERIFY(QFontMetricsF(f).horizontalAdvance(line.toString())<=l["width"].toInt()-16);
        }
        auto unbroken=q; unbroken["text"]=QString(800,'W');
        auto l=QuoteRenderer::layout({3840,2160},unbroken,"devout-gold");
        QVERIFY(l["lines"].toArray().size()>3);
        QVERIFY(l["font_pixels"].toInt()>=42);
        QString rebuilt; for(const auto &line:l["lines"].toArray()) rebuilt+=line.toString();
        QCOMPARE(rebuilt,QString(800,'W'));
        unbroken["text"]=QString(1800,'W');
        QVERIFY_THROWS_EXCEPTION(std::runtime_error, QuoteRenderer::layout({3840,2160},unbroken,"devout-monochrome"));
        auto blank=q; blank["reference"]=""; blank["translation"]="";
        l=QuoteRenderer::layout({3840,2160},blank,"devout-gold");
        QVERIFY(l["refs"].toArray().isEmpty()); QCOMPARE(l["gap"].toInt(),0);
    }
    void trueTwoLineInitial() {
        for(const QString &style : {QString("devout-gold"),QString("devout-monochrome"),QString("devout-storm")}) {
            QJsonObject q{{"text",QString("  “(A ")+QString("generated fixture words for wrapping. ").repeated(9)},{"reference",""}};
            auto l=QuoteRenderer::layout({3840,2160},q,style);
            auto cap=l["dropcap"].toObject();
            QVERIFY(!cap.isEmpty()); QCOMPARE(cap["char"].toString(),QString("A"));
            QCOMPARE(cap["prefix"].toString(),QString("  “("));
            QCOMPARE(cap["display_prefix"].toString(),QString("“("));
            QCOMPARE(cap["rows"].toInt(),2);
            QFont body("Liberation Serif"); body.setPixelSize(l["font_pixels"].toInt()); body.setItalic(style!="devout-gold");
            QPainterPath path; path.addText(QPointF(0,0),body,"H");
            const double target=l["step"].toInt()+path.boundingRect().height();
            QVERIFY(qAbs(cap["height"].toDouble()-target)<1.5);
            QFont ornate("Cinzel Decorative"); ornate.setPixelSize(cap["font_pixels"].toInt());
            QPainterPath actual; actual.addText(QPointF(0,0),ornate,"A");
            QCOMPARE(cap["height"].toDouble(),actual.boundingRect().height());
            auto offsets=l["line_offsets"].toArray(); QVERIFY(offsets.size()>=3);
            QCOMPARE(offsets[0].toInt(),cap["indent"].toInt()); QCOMPARE(offsets[1].toInt(),cap["indent"].toInt()); QCOMPARE(offsets[2].toInt(),0);
            QString bodyText; for(const auto &line:l["lines"].toArray()) bodyText+=line.toString();
            QVERIFY(bodyText.startsWith("generated"));
            q["dropcap"]=false; auto plain=QuoteRenderer::layout({3840,2160},q,style);
            QVERIFY(plain["dropcap"].isNull()); QVERIFY(plain["lines"].toArray()[0].toString().startsWith("“(A"));
            for(const auto &v:plain["line_offsets"].toArray()) QCOMPARE(v.toInt(),0);
        }
        for(const QString &start : {QString("7"),QString::fromUtf8("É"),QString::fromUtf8("Б"),QString::fromUtf8("神")}) {
            auto l=QuoteRenderer::layout({3840,2160},{{"text",start+" generated fixture"}},"devout-gold");
            QVERIFY(l["dropcap"].isNull()); QVERIFY(l["lines"].toArray()[0].toString().startsWith(start));
        }
        bool foundDense=false;
        for(int count=90;count<=160;++count) {
            try {
                auto l=QuoteRenderer::layout({3840,2160},{{"text",QString("Dense copy ").repeated(count)}},"devout-gold");
                if(l["font_pixels"].toInt()<60) { QVERIFY(l["dropcap"].isNull()); foundDense=true; break; }
            } catch(const std::runtime_error &) {}
        }
        QVERIFY(foundDense);
    }
    void footerValidationAndPresets() {
        QCOMPARE(QuoteRenderer::defaultFooter(),QString("TO GOD BE THE GLORY"));
        const QStringList expected{"TO GOD BE THE GLORY","SOLI DEO GLORIA","WALK BY FAITH","The way. The truth. The life.","BE STILL AND KNOW","CHRIST IS OUR HOPE"};
        QCOMPARE(QuoteRenderer::footerPresets(),expected);
        for(const auto &text:expected) QuoteRenderer::validateFooter(text);
        QuoteRenderer::validateFooter(""); QuoteRenderer::validateFooter(QString(80,'i'));
        for(const auto &text:{QString(81,'i'),QString(80,'W'),QString("bad\nline"),QString("bad\tline"),QString("bad\rline"),QString(QChar(0x200b))})
            QVERIFY_THROWS_EXCEPTION(std::runtime_error, QuoteRenderer::validateFooter(text));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::validateFooter("",{0,0}));
    }
    void compositionProtectsPhotograph() {
        // Synthetic coordinate pattern, explicitly not a photograph.
        QImage source(3840,2160,QImage::Format_RGB32);
        for(int y=0;y<source.height();++y) for(int x=0;x<source.width();++x) source.setPixel(x,y,qRgb(x%256,y%256,(x/8+y/8)%256));
        const QImage frozen=source.copy();
        QJsonObject q{{"text","A generated fixture quotation to prove typography exists."},{"reference","Fixture"},{"dropcap",true}};
        for(const QString &style:{QString("devout-gold"),QString("devout-monochrome"),QString("devout-storm")}) {
            const auto result=QuoteRenderer::render(source,q,style,"");
            QCOMPARE(result.size(),source.size()); QVERIFY(result!=source); QCOMPARE(source,frozen);
            const int boundary=qCeil(source.width()*(style=="devout-monochrome"?.49:.71));
            const int shift=style=="devout-storm"?qRound(source.width()*.28):0;
            QCOMPARE(result.copy(boundary,0,source.width()-boundary,source.height()),source.copy(boundary-shift,0,source.width()-boundary,source.height()));
            const QColor bg(style=="devout-gold"?"#0c1727":"#090909");
            QCOMPARE(result.pixelColor(0,0),bg);
            const int start=qRound(source.width()*(style=="devout-monochrome"?.26:.32));
            QCOMPARE(result.pixelColor(start,0),bg);
            // Cross and body ink must actually be painted, not just metadata.
            QVERIFY(result.pixelColor(108,360)!=bg);
            auto l=QuoteRenderer::layout(source.size(),q,style);
            bool ink=false;
            for(int y=l["y"].toInt();y<l["bottom"].toInt();++y) for(int x=96;x<800;++x) if(result.pixelColor(x,y)!=bg) ink=true;
            QVERIFY(ink);
        }
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::render(source,{{"text",""}},"devout-gold",""));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::render(source,q,"typo",""));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::render(source,q,"devout-gold","bad\nfooter"));
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::render({},q,"devout-gold",""));
    }
    void monitorCanvasReframesBeforeTypography() {
        QImage source(3840,2160,QImage::Format_RGB32);
        for(int y=0;y<2160;++y) for(int x=0;x<3840;++x)
            source.setPixel(x,y,qRgb(x%251,y%251,(x/8+y/8)%251));
        const auto original=source.copy();
        const QJsonObject q{{"text","Be still and know that I am God."},{"reference","Psalm 46:10"}};
        for(const auto size:{QSize(1920,1200),QSize(3840,2400),QSize(3840,2160),QSize(1920,1080)}) {
            auto scaled=source.scaled(size,Qt::KeepAspectRatioByExpanding,Qt::SmoothTransformation);
            auto photo=scaled.copy((scaled.width()-size.width())/2,(scaled.height()-size.height())/2,size.width(),size.height());
            for(const auto &style:{QString("devout-gold"),QString("devout-storm"),QString("devout-monochrome")}) {
                auto actual=QuoteRenderer::render(source,q,style,"",size);
                QCOMPARE(actual.size(),size);
                QCOMPARE(actual,QuoteRenderer::render(photo,q,style,""));
                auto layout=QuoteRenderer::layout(size,q,style);
                QVERIFY(layout["x"].toInt()>=0);
                QVERIFY(layout["bottom"].toInt()<size.height());
            }
            QCOMPARE(QuoteRenderer::render(source,{},"devout-gold","",size),original);
        }
        QCOMPARE(QuoteRenderer::render(source,q,"devout-gold","",source.size()),
                 QuoteRenderer::render(source,q,"devout-gold",""));
        QCOMPARE(source,original);
        QVERIFY_THROWS_EXCEPTION(std::runtime_error,QuoteRenderer::render(source,q,"devout-gold","",QSize(0,1200)));
        // Reject an excessive expanded photo before allocating it; this tiny
        // fixture reaches the same guard without risking a giant RED image.
        QImage thin(3840,1,QImage::Format_RGB32); thin.fill(Qt::gray);
        QString error;
        try { QuoteRenderer::render(thin,q,"devout-gold","",QSize(1,5)); }
        catch(const std::runtime_error &e) { error=QString::fromUtf8(e.what()); }
        QCOMPARE(error,QString("Framed photograph exceeds supported dimensions."));
    }
    void footerUsesSharedBaseline() {
        QImage source(3840,2160,QImage::Format_RGB32); source.fill(Qt::black);
        const QJsonObject q{{"text","Generated words"}};
        const QString footer="The way. The truth. The life.";
        const auto blank=QuoteRenderer::render(source,q,"devout-gold","");
        const auto actual=QuoteRenderer::render(source,q,"devout-gold",footer);
        QVERIFY(actual!=blank);
        QImage expected=blank.copy();
        QFont font("Liberation Sans"); font.setPixelSize(19);
        QPainterPath cap; cap.addText(QPointF(0,0),font,"H");
        QPainter painter(&expected); painter.setRenderHint(QPainter::Antialiasing); painter.setRenderHint(QPainter::TextAntialiasing);
        painter.setFont(font); painter.setPen(QColor("#9cafbf"));
        const double baseline=1920-cap.boundingRect().top();
        double x=99;
        for(auto ch:footer) {
            painter.drawText(QPointF(qRound(x),baseline),QString(ch));
            x+=QFontMetricsF(font).horizontalAdvance(QString(ch))+5;
        }
        painter.end();
        QCOMPARE(actual,expected);
        // Every full stop has ink near the shared baseline, not at cap-top.
        x=99; int periods=0;
        for(auto ch:footer) {
            if(ch=='.') {
                bool bottom=false,raised=false;
                for(int y=1918;y<1937;++y) for(int dx=0;dx<5;++dx) {
                    if(actual.pixel(qRound(x)+dx,y)!=blank.pixel(qRound(x)+dx,y)) {
                        bottom|=y>=1930; raised|=y<1928;
                    }
                }
                QVERIFY(bottom); QVERIFY(!raised); ++periods;
            }
            x+=QFontMetricsF(font).horizontalAdvance(QString(ch))+5;
        }
        QCOMPARE(periods,3);
    }
    void exactLimitsAndUnicodeWrapping() {
        QJsonObject q{{"text",QString(1800,'i')},{"reference",QString(120,'r')},{"translation",QString(40,'v')},{"dropcap",false}};
        auto l=QuoteRenderer::layout({3840,2160},q,"devout-gold");
        QVERIFY(l["font_pixels"].toInt()>=42);
        q["text"]=QString::fromUtf8("神 7 É é 😀\nSecond\tparagraph");
        l=QuoteRenderer::layout({3840,2160},q,"devout-gold");
        QVERIFY(l["dropcap"].isNull());
        QStringList lines; for(const auto &line:l["lines"].toArray()) lines<<line.toString();
        QVERIFY(lines.join(' ').contains(QString::fromUtf8("神 7 É é 😀")));
        QVERIFY(lines.join(' ').contains("Second paragraph"));
        q["reference"]=""; q["translation"]="WEB · user notation";
        QCOMPARE(QuoteRenderer::layout({3840,2160},q,"devout-gold")["attribution"].toString(),QString("WEB · user notation"));
    }
    void allLatinInitials_data() {
        QTest::addColumn<QString>("letter");
        for(char c='A';c<='Z';++c) QTest::newRow(QByteArray(1,c).constData())<<QString(QChar(c));
        for(char c='a';c<='z';++c) QTest::newRow(QByteArray(1,c).constData())<<QString(QChar(c));
    }
    void allLatinInitials() {
        QFETCH(QString,letter);
        const auto l=QuoteRenderer::layout({3840,2160},{{"text","\""+letter+QString(" generated words. ").repeated(10)}},"devout-gold");
        const auto cap=l["dropcap"].toObject();
        QCOMPARE(cap["char"].toString(),letter);
        QCOMPARE(cap["display_prefix"].toString(),QString("\""));
        QVERIFY(qAbs(cap["height"].toDouble()-cap["target_height"].toDouble())<1.5);
    }
    void workerRendersDeterministically() {
        QImage source(3840,2160,QImage::Format_RGB32); source.fill(Qt::gray);
        QJsonObject q{{"text","Generated worker fixture"}};
        auto task=std::async(std::launch::async,[source,q]() { return QuoteRenderer::render(source,q,"devout-gold","Mixed. Case."); });
        QCOMPARE(task.get(),QuoteRenderer::render(source,q,"devout-gold","Mixed. Case."));
        auto wrongThread=std::async(std::launch::async,[]() {
            try { QuoteRenderer::initializeFonts(); return false; } catch(const std::runtime_error &) { return true; }
        });
        QVERIFY(wrongThread.get());
    }
    void realAssetMatrix() {
        const QString theme=qEnvironmentVariable("DEVOUT_TEST_THEME"), artifacts=qEnvironmentVariable("DEVOUT_RENDERER_ARTIFACTS");
        if(theme.isEmpty() || artifacts.isEmpty()) QSKIP("Set DEVOUT_TEST_THEME and DEVOUT_RENDERER_ARTIFACTS for real approved scene qualification.");
        QVERIFY(QDir().mkpath(artifacts));
        QFile catalog(theme+"/scenes.json"); QVERIFY(catalog.open(QIODevice::ReadOnly));
        const auto scenes=QJsonDocument::fromJson(catalog.readAll()).array(); QCOMPARE(scenes.size(),3);
        QFile versesFile(theme+"/verses.json"); QVERIFY(versesFile.open(QIODevice::ReadOnly));
        const auto verses=QJsonDocument::fromJson(versesFile.readAll()).array(); QVERIFY(!verses.isEmpty());
        QStringList footers=QuoteRenderer::footerPresets(); footers<<""<<"Custom footer. Test.";
        int outputs=0;
        for(const auto &value:scenes) {
            const auto scene=value.toObject(); const QString path=theme+"/"+scene["file"].toString();
            QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly)); const QByteArray raw=file.readAll(); file.close();
            const auto hash=QCryptographicHash::hash(raw,QCryptographicHash::Sha256);
            const QImage source=QImage::fromData(raw); QCOMPARE(source.size(),QSize(3840,2160));
            const auto clean=QuoteRenderer::render(source,{},scene["quote_style"].toString(),""); QCOMPARE(clean,source);
            QVERIFY(clean.save(artifacts+"/"+scene["id"].toString()+"-image-only.png")); ++outputs;
            for(const auto &verse:verses) QVERIFY(!QuoteRenderer::layout(source.size(),verse.toObject(),scene["quote_style"].toString()).isEmpty());
            for(bool dropcap:{false,true}) for(int i=0;i<footers.size();++i) {
                auto quote=verses[0].toObject(); quote["dropcap"]=dropcap;
                const auto image=QuoteRenderer::render(source,quote,scene["quote_style"].toString(),footers[i]);
                const int edge=qCeil(3840*(scene["quote_style"].toString()=="devout-monochrome"?.49:.71));
                const int shift=scene["quote_style"].toString()=="devout-storm"?qRound(3840*.28):0;
                QCOMPARE(image.copy(edge,0,3840-edge,2160),source.copy(edge-shift,0,3840-edge,2160));
                const QString name=QString("/%1-cap%2-footer%3.png").arg(scene["id"].toString()).arg(dropcap?1:0).arg(i);
                QVERIFY(image.save(artifacts+name)); ++outputs;
                QFile metadataFile(artifacts+name+".json"); QVERIFY(metadataFile.open(QIODevice::WriteOnly));
                QVERIFY(metadataFile.write(QJsonDocument(QuoteRenderer::layout(source.size(),quote,scene["quote_style"].toString())).toJson())>0);
            }
            QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(QCryptographicHash::hash(file.readAll(),QCryptographicHash::Sha256),hash);
        }
        QCOMPARE(outputs,51);
    }
    void imageOnlyPreservesDecodedPixels() {
        // Explicitly generated synthetic fixture, not a scene photograph.
        QImage source(384,216,QImage::Format_ARGB32);
        for(int y=0;y<source.height();++y) for(int x=0;x<source.width();++x)
            source.setPixel(x,y,qRgba(x%256,y%256,(x+y)%256,(x+y)%256));
        QImage original=source.copy();
        QCOMPARE(QuoteRenderer::render(source,{},"devout-storm",""),original);
        QCOMPARE(source,original);
    }
};
QTEST_MAIN(RendererTests)
#include "test_renderer.moc"
