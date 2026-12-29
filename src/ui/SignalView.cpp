#include "Diagnostics.h"
#include <QApplication>
#include <QClipboard>
#include <QHeaderView>
#include <QScrollBar>

namespace talk {
SignalView::SignalView(Store& db) : store(db), data(db.recentSignals()) {
    setProperty("kind","card");
    auto* col=column(this,20,14);
    search=field("搜索 Call-ID、消息或 CSeq","signalSearch");
    search->addAction(symbol("search"),QLineEdit::LeadingPosition);
    search->setMaxLength(512);
    direction=new Dropdown;
    direction->setObjectName("signalDirection");
    direction->addItems({"全部方向","仅发送","仅接收"});
    direction->setMinimumSize(120,40);
    auto* save=button("导出 CSV","download","primary","exportSignals");
    auto* clear=tool("delete","清空本地信令摘要","clearSignals");
    auto* top=row();
    top->addWidget(search,1); top->addWidget(direction);
    top->addWidget(save); top->addWidget(clear);
    col->addLayout(top);
    body=new QStackedWidget;
    messages=table({"时间","方向","SIP 消息首行","CSeq","Call-ID"},"signalsTable");
    messages->horizontalHeader()->setStretchLastSection(false);
    messages->setColumnWidth(0,120); messages->setColumnWidth(1,74);
    messages->setColumnWidth(3,127); messages->setColumnWidth(4,126);
    messages->horizontalHeader()->setSectionResizeMode(2,QHeaderView::Stretch);
    body->addWidget(messages);
    body->addWidget(emptyState("signal","暂无信令","拨打或接听电话后，这里会显示 SIP 消息。"));
    body->addWidget(emptyState("search","没有匹配的信令","请检查过滤条件，或清除搜索内容查看全部。"));
    col->addWidget(body,1);
    col->addWidget(rule());
    auto* actions=row();
    current=label({},"mono");
    current->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    current->setTextInteractionFlags(Qt::TextSelectableByMouse);
    filter=button("仅看本次",{},"link","oneCall");
    copy=tool("copy","复制 Call-ID","copyId");
    actions->addWidget(current,1); actions->addWidget(copy); actions->addWidget(filter);
    col->addLayout(actions);
    count=label({},"small"); col->addWidget(count);
    connect(filter,&QPushButton::clicked,this,[this]{
        if (auto* item=messages->item(messages->currentRow(),4)) forCall(item->text());
    });
    connect(copy,&QPushButton::clicked,this,[this]{
        if (auto* item=messages->item(messages->currentRow(),4)) {
            QApplication::clipboard()->setText(item->text());
            emit message("Call-ID 已复制",false);
        }
    });
    connect(clear,&QPushButton::clicked,this,[this]{
        if (data.empty() || !confirm(this,"清空信令","将删除本机保存的全部 SIP 消息摘要，操作无法撤销。","清空")) return;
        if (!store.clearSignals()) { emit message(store.error(),true); return; }
        data.clear(); refresh();
    });
    connect(save,&QPushButton::clicked,this,&SignalView::exportFile);
    connect(search,&QLineEdit::textChanged,this,&SignalView::refresh);
    connect(direction,&QComboBox::currentIndexChanged,this,&SignalView::refresh);
    connect(messages,&QTableWidget::itemSelectionChanged,this,&SignalView::updateFooter);
    connect(messages,&QTableWidget::cellDoubleClicked,this,[this](int i,int){
        if(auto* item=messages->item(i,4)) forCall(item->text());
    });
    refresh();
}
bool SignalView::matches(const Signal& s) const {
    int option=direction->currentIndex();
    if ((option==1 && !s.outbound) || (option==2 && s.outbound)) return false;
    auto key=search->text().trimmed();
    if (key.isEmpty()) return true;
    return from(s.sipId).contains(key,Qt::CaseInsensitive) ||
           from(s.firstLine).contains(key,Qt::CaseInsensitive) ||
           from(s.cseq).contains(key,Qt::CaseInsensitive);
}
void SignalView::appendRow(const Signal& s) {
    if (!matches(s)) return;
    int i=messages->rowCount();
    messages->insertRow(i);
    messages->setItem(i,0,cell(when(s.timestamp,true).right(12),"#5e6a85",true));
    messages->item(i,0)->setToolTip(when(s.timestamp,true));
    auto* dir=cell(s.outbound?"发送":"接收",s.outbound?"#5346cf":"#0b846f");
    dir->setIcon(symbol(s.outbound?"out":"in",s.outbound?"#5346cf":"#0b846f",14));
    messages->setItem(i,1,dir);
    messages->setItem(i,2,cell(from(s.firstLine),{},true));
    messages->setItem(i,3,cell(from(s.cseq),{},true));
    messages->setItem(i,4,cell(from(s.sipId),"#627391",true));
}
void SignalView::updateFooter() {
    auto* item=messages->item(messages->currentRow(),4);
    auto value=item ? "Call-ID   "+item->text() : "选中一行可复制 Call-ID 或查看此通话的所有消息";
    current->setText(value);
    current->setToolTip(value.toHtmlEscaped());
    filter->setEnabled(item!=nullptr);
    copy->setEnabled(item!=nullptr);
    count->setText(QString("显示 %1 / %2 条    ·    本机保留最近 5,000 条摘要    ·    导出内容遵循当前筛选条件")
        .arg(messages->rowCount()).arg(data.size()));
    body->setCurrentIndex(messages->rowCount()?0:(data.empty()?1:2));
}
void SignalView::refresh() {
    messages->setUpdatesEnabled(false);
    messages->setRowCount(0);
    for(const auto& s:data) appendRow(s);
    messages->setUpdatesEnabled(true);
    if(messages->rowCount()) messages->selectRow(messages->rowCount()-1);
    updateFooter();
}
void SignalView::forCall(const QString& id) {
    direction->setCurrentIndex(0);
    search->setText(id);
}
void SignalView::add(const Signal& s) {
    if (!store.appendSignal(s)) emit message(store.error(),true);
    auto* bar=messages->verticalScrollBar();
    bool follow=bar->value()>=bar->maximum()-2;
    if (data.size()>=5000) {
        if(matches(data.front())) messages->removeRow(0);
        data.pop_front();
    }
    data.append(s);
    appendRow(s);
    if (follow) messages->scrollToBottom();
    updateFooter();
}
bool SignalView::exportTo(const QString& path, QString& error) const {
    QList<QStringList> rows={{"本地时间","Unix ms","方向","SIP 消息首行","CSeq","Call-ID"}};
    for(auto& s:data) if(matches(s)) rows << QStringList{when(s.timestamp,true),QString::number(s.timestamp),
        s.outbound?"TX":"RX",from(s.firstLine),from(s.cseq),from(s.sipId)};
    if (rows.size()==1) { error="没有满足条件的信令"; return false; }
    return writeCsv(path,rows,error);
}
void SignalView::exportFile() {
    if(!messages->rowCount()) { emit message("当前没有可导出的信令",true); return; }
    auto path=chooseExport(this,"BUPT-Talk-SIP");
    if(path.isEmpty()) return;
    QString err;
    if (exportTo(path,err)) emit message("已导出当前筛选的 SIP 消息",false);
    else emit message(err,true);
}
} // namespace talk
