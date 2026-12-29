#include "Diagnostics.h"
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace talk {
namespace {
using Value = std::optional<double>;
QString fmt(Value value, int digits = 1, QString missing = "—") {
    return value ? QString::number(*value,'f',digits) : missing;
}
const QColor upColor("#5e50e5"), downColor("#04997f");
}
Sample Sample::derive(const Stats& s,const Stats* last) {
    Sample sample{s,{},{}};
    if (last && last->medium==s.medium && last->id==s.id && s.timestamp>last->timestamp) {
        double ms = s.timestamp - last->timestamp;
        if(s.txBytes>=last->txBytes) sample.up=8.0*(s.txBytes-last->txBytes)/ms;
        if(s.rxBytes>=last->rxBytes) sample.down=8.0*(s.rxBytes-last->rxBytes)/ms;
    }
    return sample;
}
class Plot final : public QWidget {
    QList<Sample> series;
public:
    Plot() { setMinimumHeight(114); }
    void setSeries(const QList<Sample>& list) { series = list.last(std::min<qsizetype>(61,list.size())); update(); }
    void paintEvent(QPaintEvent*) override {
        if(series.empty()) return;
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QFont f("Segoe UI"); f.setPixelSize(12); p.setFont(f);
        QRectF graph(46,14,width()-70,height()-41);
        double maxRate = 10;
        for(const auto& point:series)
            maxRate = std::max({maxRate,point.up.value_or(0),point.down.value_or(0)});
        double scale=std::pow(10., std::floor(std::log10(maxRate/4.)));
        maxRate=4.0*scale*std::ceil(maxRate*1.04/(4.0*scale));
        for(int i=0;i<5;++i) {
            double y=graph.bottom()-graph.height()*i/4.;
            p.setPen(QColor("#e9ecf5")); p.drawLine(QPointF(graph.left(),y),QPointF(graph.right(),y));
            p.setPen(QColor("#8290aa"));
            p.drawText(QRectF(0,y-10,39,20),Qt::AlignRight|Qt::AlignVCenter,QString::number(maxRate*i/4.,'g',4));
        }
        int elapsed=(series.back().stats.timestamp-series.front().stats.timestamp)/1000;
        int period=elapsed<8?8:(elapsed<16?16:(elapsed<32?32:60));
        for(int i=0;i<=4;++i) {
            double x=graph.left()+graph.width()*i/4.;
            p.drawText(QRectF(x-24,graph.bottom()+5,48,20),Qt::AlignCenter,QString::number((i-4)*period/4)+" s");
        }
        p.setClipRect(graph.adjusted(-2,-2,3,3));
        auto trace=[&](bool tx,QColor color) {
            bool active=false;
            QPainterPath path;
            QPointF last;
            qint64 reference=series.back().stats.timestamp;
            for (const auto& point:series) {
                Value rate=tx ? point.up : point.down;
                if(!rate) { active=false; continue; }
                double x=graph.right() - graph.width()*(reference-point.stats.timestamp)/(1000.*period);
                double y=graph.bottom() - graph.height()*(*rate)/maxRate;
                last=QPointF(x,y);
                if(!active) path.moveTo(last);
                else path.lineTo(last);
                active=true;
            }
            QPen pen(color,2.3,tx ? Qt::SolidLine : Qt::DashLine,Qt::RoundCap,Qt::RoundJoin);
            p.setPen(pen); p.drawPath(path);
            if(active) { p.setPen(Qt::NoPen); p.setBrush(color); p.drawEllipse(last,3.5,3.5); p.setBrush(Qt::NoBrush); }
        };
        trace(true,upColor); trace(false,downColor);
    }
};

QualityView::QualityView() {
    setProperty("kind","card");
    auto* col=column(this,22,14);
    auto* heading=row();
    summary=label("等待通话","bold");
    summary->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    medium=new Dropdown;
    medium->setObjectName("mediaType");
    medium->addItems({"音频流","视频流"});
    medium->setMinimumSize(108,38);
    save=button("导出数据","download","primary","exportStats");
    heading->addWidget(summary,1); heading->addWidget(medium); heading->addWidget(save);
    col->addLayout(heading);
    body=new QStackedWidget;
    auto* content=new QWidget;
    auto* inner=column(content,0,14);
    auto* metrics=row();
    QStringList names={"上行  kbit/s","下行  kbit/s","接收丢包率  %","平均抖动  ms"};
    for (int i=0;i<4;++i) {
        auto* m=new QFrame;
        m->setStyleSheet("QFrame#metric{background:#f6f7fc;border-radius:11px;}");
        m->setObjectName("metric");
        auto* box=column(m,14,3);
        box->addWidget(label(names[i],"muted"));
        rates[i]=label("—","number");
        rates[i]->setObjectName("metric"+QString::number(i));
        if(i<2) rates[i]->setStyleSheet("color:"+(i?downColor:upColor).name()+";");
        box->addWidget(rates[i]);
        metrics->addWidget(m,1);
    }
    inner->addLayout(metrics);
    auto* line=row();
    line->addWidget(label("RTP 码率趋势","heading")); line->addStretch();
    auto* up=label("━  上行");
    auto* down=label("┄  下行");
    up->setStyleSheet("color:#5e50e5;"); down->setStyleSheet("color:#048b72;");
    line->addWidget(up); line->addWidget(down);
    inner->addLayout(line);
    graph=new Plot;
    inner->addWidget(graph,1);
    inner->addWidget(rule());
    codec=label({},"bold");
    codec->setObjectName("streamInfo");
    codec->setWordWrap(true);
    packetTotals=label({},"muted");
    inner->addWidget(codec); inner->addWidget(packetTotals);
    body->addWidget(content);
    body->addWidget(emptyState("pulse","暂无媒体采样","接通后约每秒采样一次，第二个有效样本起显示码率。"));
    col->addWidget(body,1);
    auto* note=label("码率按相邻样本的 RTP 负载字节差计算。丢包率与平均抖动取自本端接收统计，缺失值显示为 —。","small");
    note->setWordWrap(true);
    col->addWidget(note);
    connect(medium,&QComboBox::currentIndexChanged,this,&QualityView::refresh);
    connect(save,&QPushButton::clicked,this,[this]{
        auto path=chooseExport(this,"BUPT-Talk-RTP");
        if(path.isEmpty()) return;
        QString err;
        if (exportTo(path,err)) emit message("本次通话的全部媒体样本已导出",false);
        else emit message(err,true);
    });
    refresh();
}
void QualityView::track(const Session& s) {
    if (!s.id) return;
    if (s.state!=State::Connected && s.state!=State::Ended) return;
    if (!s.connected) return;
    if (call.id!=s.id || call.started!=s.started) {
        streams[0].clear(); streams[1].clear();
        medium->setCurrentIndex(s.mode==Mode::Video ? 1 : 0);
    }
    call=s;
    refresh();
}
void QualityView::add(const Stats& s) {
    if(s.id!=call.id || call.ended) return;
    auto& samples=streams[s.medium=="video"];
    samples.append(Sample::derive(s,samples.isEmpty()?nullptr:&samples.back().stats));
    refresh();
}
void QualityView::refresh() {
    if(call.id) {
        QString text=QString("%1   %2  ·  %3通话").arg(call.ended?"上次接通":"通话中",endpoint(from(call.peer)),modeName(call.mode));
        summary->setText(summary->fontMetrics().elidedText(text,Qt::ElideMiddle,std::max(315,summary->width())));
        summary->setToolTip("Call-ID  "+from(call.sipId));
    }
    auto& list=streams[medium->currentIndex()];
    save->setEnabled(!streams[0].empty() || !streams[1].empty());
    medium->setEnabled(call.mode==Mode::Video);
    body->setCurrentIndex(list.empty()?1:0);
    if (list.empty()) return;
    auto& point = list.back();
    auto& s=point.stats;
    rates[0]->setText(fmt(point.up)); rates[1]->setText(fmt(point.down));
    rates[2]->setText(fmt(s.lossPercent,2)); rates[3]->setText(fmt(s.jitterMs,2));
    graph->setSeries(list);
    QString details = QString("%1 / %2   ·   %3 个样本   ·   RTT %4 ms")
        .arg(from(s.codec),from(s.direction)).arg(list.size()).arg(fmt(s.rttMs,2));
    if (s.medium=="video") {
        details += QString("   ·   发送 %1×%2").arg(s.sendWidth).arg(s.sendHeight);
        if (s.remoteWidth && s.remoteHeight && s.rxPackets)
            details += QString("   ·   接收 %1×%2").arg(s.remoteWidth).arg(s.remoteHeight);
    }
    codec->setText(details);
    packetTotals->setText(QString("累计发送  %1 包      接收  %2 包      丢失  %3 包      采样时间  %4")
        .arg(s.txPackets).arg(s.rxPackets).arg(s.rxLost).arg(when(s.timestamp,true).right(12)));
}
bool QualityView::exportTo(const QString& path, QString& error) const {
    QList<QStringList> rows={{"Call-ID","Unix ms","medium","codec","direction","txPackets","rxPackets","txBytes",
        "rxBytes","rxLost","lossPercent","jitterMs","txKbitSec","rxKbitSec","rttMs","txUpdates",
        "rxUpdates","reordered","duplicates","localWidth","localHeight","remoteWidth","remoteHeight",
        "sendWidth","sendHeight","targetBps"}};
    for (const auto& list:streams) for(const auto& p:list) {
        const auto& s=p.stats;
        rows << QStringList{from(call.sipId),QString::number(s.timestamp),from(s.medium),from(s.codec),from(s.direction),
            QString::number(s.txPackets),QString::number(s.rxPackets),QString::number(s.txBytes),QString::number(s.rxBytes),
            QString::number(s.rxLost),fmt(s.lossPercent,5,{}),fmt(s.jitterMs,4,{}),fmt(p.up,4,{}),fmt(p.down,4,{}),
            fmt(s.rttMs,4,{}),QString::number(s.txUpdates),QString::number(s.rxUpdates),QString::number(s.reordered),
            QString::number(s.duplicates),QString::number(s.localWidth),QString::number(s.localHeight),
            QString::number(s.remoteWidth),QString::number(s.remoteHeight),QString::number(s.sendWidth),
            QString::number(s.sendHeight),QString::number(s.targetBps)};
    }
    if(rows.size()==1) {error="无媒体样本";return false;}
    return writeCsv(path,rows,error);
}
} // namespace talk
