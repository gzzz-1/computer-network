#include "Directory.h"
#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QHeaderView>
#include <QMenu>

namespace talk {
namespace {
QWidget* tools(std::initializer_list<QPushButton*> buttons) {
    auto* w = new QWidget;
    auto* r = row(w,1);
    for (auto* b : buttons) r->addWidget(b);
    r->addStretch();
    return w;
}
QLabel* avatar(const QString& title) {
    auto* a = label(title.left(1).toUpper());
    a->setFixedSize(36,36);
    a->setAlignment(Qt::AlignCenter);
    a->setStyleSheet("background:#eeedff;border-radius:18px;color:#5b50e1;font-weight:600;");
    return a;
}
QString compact(QString uri) {
    if (uri.startsWith("sip:")) uri.remove(0,4);
    return uri;
}
QStringList allFields(const Record& r) {
    return {r.uri,r.incoming ? "呼入" : "呼出", r.video ? "视频" : "语音", r.result,
        when(r.started,true),r.connected ? when(r.connected,true) : "",when(r.ended,true),
        r.elapsed(),QString::number(r.status),r.reason,r.callId};
}
} // namespace
Directory::Directory(Store& database, QWidget* window) : QObject(window), store(database), owner(window) {
    peoplePage = card();
    auto* people = column(peoplePage,22,18);
    auto* top = row();
    query = field("搜索姓名或 SIP 地址","searchContacts");
    query->addAction(symbol("search"),QLineEdit::LeadingPosition);
    auto* create = button("添加联系人","add","primary","newContact");
    top->addWidget(query,1);
    top->addWidget(create);
    people->addLayout(top);
    peopleBody = new QStackedWidget;
    people->addWidget(peopleBody,1);
    names = table({"姓名","SIP 地址","操作"},"contacts");
    names->verticalHeader()->setDefaultSectionSize(58);
    names->horizontalHeader()->setStretchLastSection(false);
    names->horizontalHeader()->setSectionResizeMode(1,QHeaderView::Stretch);
    names->setColumnWidth(0,165);
    names->setColumnWidth(2,184);
    peopleBody->addWidget(names);
    peopleBody->addWidget(emptyState("contacts","还没有联系人","添加同组同学的姓名和 SIP 地址，即可直接呼叫。"));
    peopleBody->addWidget(emptyState("search","没有匹配的联系人","换个姓名或地址试试"));
    connect(query,&QLineEdit::textChanged,this,&Directory::refreshPeople);
    connect(create,&QPushButton::clicked,this,[this]{ edit({}); });
    connect(names,&QTableWidget::cellDoubleClicked,this,[this](int i,int){
        if (auto* c = names->item(i,1)) emit picked(c->text());
    });

    historyPage = card();
    auto* past = column(historyPage,22,18);
    auto* filters = row();
    pastQuery = field("搜索姓名、地址或 Call-ID","searchHistory");
    pastQuery->addAction(symbol("search"),QLineEdit::LeadingPosition);
    type = new Dropdown;
    type->setObjectName("historyType");
    type->addItems({"全部通话","语音通话","视频通话","未接来电","已取消","已拒接"});
    type->setMinimumSize(123,40);
    auto* save = button("导出","download","base","exportCalls");
    erase = tool("delete","清空通话记录","clearCalls");
    filters->addWidget(pastQuery,1); filters->addWidget(type);
    filters->addWidget(save); filters->addWidget(erase);
    past->addLayout(filters);
    historyBody = new QStackedWidget;
    past->addWidget(historyBody,1);
    calls = table({"联系人 / 地址","类型","结果","时长","开始时间","操作"},"calls");
    calls->verticalHeader()->setDefaultSectionSize(52);
    calls->horizontalHeader()->setStretchLastSection(false);
    calls->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    const int widths[] = {0,62,108,82,115,112};
    for(int i=1;i<6;++i) calls->setColumnWidth(i,widths[i]);
    historyBody->addWidget(calls);
    historyBody->addWidget(emptyState("history","暂无通话记录","结束通话后可在这里查看通话详情。"));
    historyBody->addWidget(emptyState("search","未找到记录","请调整搜索内容或筛选条件"));
    connect(pastQuery,&QLineEdit::textChanged,this,&Directory::refreshHistory);
    connect(type,&QComboBox::currentIndexChanged,this,&Directory::refreshHistory);
    connect(save,&QPushButton::clicked,this,&Directory::exportHistory);
    connect(erase,&QPushButton::clicked,this,[this]{
        if (!confirm(owner,"清空通话记录","将删除此配置下的全部本地通话记录，操作无法撤销。","全部清空")) return;
        if (!store.eraseHistory()) emit message(store.error(),true);
        refresh();
    });
    connect(calls,&QTableWidget::cellDoubleClicked,this,[this](int i,int){
        auto list = filtered(); if(i >= 0 && i < list.size()) showRecord(list.at(i));
    });

    recentPanel = card();
    auto* wrap = column(recentPanel);
    wrap->setContentsMargins(22,12,22,12);
    auto* heading = row();
    heading->addWidget(label("最近通话","heading"));
    heading->addStretch();
    auto* more = button("查看全部",{},"link","allCalls");
    more->setIcon(symbol("right","#584ed5",16));
    more->setLayoutDirection(Qt::RightToLeft);
    heading->addWidget(more);
    wrap->addLayout(heading);
    recentBody = new QStackedWidget;
    recentList = new QWidget;
    recent = column(recentList);
    recentBody->addWidget(recentList);
    recentBody->addWidget(emptyState("history","暂无通话记录","通话结束后，在这里一键回拨"));
    wrap->addWidget(recentBody,1);
    connect(more,&QPushButton::clicked,this,[this]{ emit browse(false); });
    refresh();
}
void Directory::refresh() {
    contacts = store.contacts();
    records = store.history();
    refreshPeople();
    refreshHistory();
    refreshRecent();
}
QString Directory::nameFor(const QString& uri) const {
    auto normalized = normalizePeer(uri);
    for (const auto& item : contacts) if (item.uri == normalized) return item.name;
    auto addr = endpoint(uri);
    if (!addr.isEmpty())
        for (const auto& item : contacts) if (endpoint(item.uri)==addr) return item.name;
    return compact(normalized.isEmpty() ? (addr.isEmpty() ? uri : addr) : normalized);
}
void Directory::add(const QString& uri) {
    for (const auto& item : contacts)
        if (item.uri == uri) { edit(item); return; }
    edit({-1,{},uri});
}
void Directory::choose(QWidget* anchor) {
    if (contacts.isEmpty()) { emit browse(true); return; }
    QMenu menu(anchor);
    for (const auto& p : contacts) {
        auto* m = menu.addAction(p.name.left(28).replace("&","&&") + "    " + p.uri);
        connect(m,&QAction::triggered,this,[this,p]{ emit picked(p.uri); });
    }
    menu.addSeparator();
    connect(menu.addAction("管理联系人"),&QAction::triggered,this,[this]{ emit browse(true); });
    menu.exec(anchor->mapToGlobal(QPoint(0,anchor->height())));
}
void Directory::edit(Contact c) {
    QDialog d(owner);
    d.setWindowTitle(c.key < 0 ? "添加联系人" : "编辑联系人");
    d.setMinimumWidth(400);
    auto* col = column(&d,24,12);
    auto* name = field("例如 张同学","contactName");
    name->setMaxLength(48);
    name->setText(c.name);
    auto* addr = field("sip:192.168.1.101:5060","contactUri");
    addr->setText(c.uri);
    auto* error = label({},"issue");
    error->setWordWrap(true);
    col->addWidget(label("姓名","bold")); col->addWidget(name);
    col->addWidget(label("SIP 地址","bold")); col->addWidget(addr); col->addWidget(error);
    auto* line = row();
    auto* cancel = button("取消");
    auto* save = button("保存","check","primary","saveContact");
    line->addStretch(); line->addWidget(cancel); line->addWidget(save);
    col->addLayout(line);
    connect(cancel,&QPushButton::clicked,&d,&QDialog::reject);
    connect(addr,&QLineEdit::returnPressed,save,&QPushButton::click);
    connect(save,&QPushButton::clicked,&d,[&]{
        if (!store.saveContact({c.key,name->text(),addr->text()})) { error->setText(store.error()); return; }
        d.accept();
    });
    if (d.exec() == QDialog::Accepted) {
        query->clear();
        refresh();
        emit message("联系人已保存",false);
    }
}
void Directory::refreshPeople() {
    names->setRowCount(0);
    auto text = query->text().trimmed();
    for (const auto& item : contacts) {
        if (!item.name.contains(text,Qt::CaseInsensitive) && !item.uri.contains(text,Qt::CaseInsensitive)) continue;
        int i=names->rowCount();
        names->insertRow(i);
        names->setItem(i,0,cell(item.name));
        names->setItem(i,1,cell(item.uri,"#516079",true));
        auto* a = tool("phone","语音呼叫");
        auto* v = tool("video","视频呼叫");
        auto* e = tool("edit","编辑");
        auto* x = tool("delete","删除");
        auto* copy = tool("copy","复制地址");
        names->setCellWidget(i,2,tools({a,v,copy,e,x}));
        connect(a,&QPushButton::clicked,this,[this,item]{ emit redial(item.uri,false); });
        connect(v,&QPushButton::clicked,this,[this,item]{ emit redial(item.uri,true); });
        connect(copy,&QPushButton::clicked,this,[this,item]{
            QApplication::clipboard()->setText(item.uri); emit message("地址已复制",false);
        });
        connect(e,&QPushButton::clicked,this,[this,item]{ edit(item); });
        connect(x,&QPushButton::clicked,this,[this,item]{
            if (!confirm(owner,"删除联系人","确定删除联系人“"+item.name+"”？")) return;
            if (!store.removeContact(item.key)) emit message(store.error(),true);
            refresh();
        });
    }
    peopleBody->setCurrentIndex(names->rowCount()?0:(contacts.empty()?1:2));
}
QList<Record> Directory::filtered() const {
    QList<Record> out;
    auto text = pastQuery->text().trimmed();
    for (const auto& r : records) {
        if (!text.isEmpty() && !(nameFor(r.uri)+" "+r.peer+" "+r.callId).contains(text,Qt::CaseInsensitive)) continue;
        if (type->currentIndex()==1 && r.video) continue;
        if (type->currentIndex()==2 && !r.video) continue;
        if (type->currentIndex()>=3 && r.result!=type->currentText()) continue;
        out.append(r);
    }
    return out;
}
void Directory::refreshHistory() {
    calls->setRowCount(0);
    erase->setEnabled(!records.empty());
    auto list=filtered();
    for (const auto& r : list) {
        int i=calls->rowCount();
        calls->insertRow(i);
        calls->setItem(i,0,cell(nameFor(r.uri)));
        calls->item(i,0)->setToolTip(r.peer.toHtmlEscaped());
        calls->item(i,0)->setIcon(symbol(r.incoming?"in":"out",r.connected?"#18846b":"#bd5268",16));
        calls->setItem(i,1,cell(r.video?"视频":"语音"));
        calls->setItem(i,2,cell(r.result,r.connected?"#087c65":"#bc4b5c"));
        calls->setItem(i,3,cell(r.elapsed(),{},true));
        calls->setItem(i,4,cell(when(r.started)));
        auto* a=tool("phone","语音回拨");
        auto* v=tool("video","视频回拨");
        auto* info=tool("info","通话详情");
        calls->setCellWidget(i,5,tools({a,v,info}));
        connect(a,&QPushButton::clicked,this,[this,r]{emit redial(r.uri,false);});
        connect(v,&QPushButton::clicked,this,[this,r]{emit redial(r.uri,true);});
        connect(info,&QPushButton::clicked,this,[this,r]{showRecord(r);});
    }
    historyBody->setCurrentIndex(calls->rowCount()?0:(records.empty()?1:2));
}
void Directory::refreshRecent() {
    clearLayout(recent);
    recentBody->setCurrentIndex(records.empty()?1:0);
    int i=0;
    for (const auto& r: records) {
        if (++i > 3) break;
        if (i>1) recent->addWidget(rule());
        auto* item = new QWidget;
        auto* line = row(item,12);
        auto title = nameFor(r.uri);
        bool known = title != compact(r.uri);
        auto* icon = known ? avatar(title) : glyph(r.video?"video":"phone","#6357df",18);
        if (!known) {
            icon->setFixedSize(36,36);
            icon->setStyleSheet("border-radius:18px;background:#f1f0ff;");
        }
        line->addWidget(icon);
        auto* peer = label(title,"bold");
        peer->setToolTip((title+'\n'+r.uri).toHtmlEscaped());
        peer->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
        line->addWidget(peer,1);
        line->addWidget(glyph(r.incoming?"in":"out",r.connected?"#199578":"#b8546d",16));
        auto* result=label((r.video?"视频  ":"语音  ")+r.result,"muted");
        result->setFixedWidth(128);
        line->addWidget(result);
        auto* elapsed = label(r.elapsed(),"mono");
        elapsed->setFixedWidth(70);
        line->addWidget(elapsed);
        auto* time = label(when(r.started),"muted");
        time->setFixedWidth(104);
        line->addWidget(time);
        auto* a=tool("phone","语音回拨"); auto* v=tool("video","视频回拨");
        line->addWidget(a); line->addWidget(v);
        connect(a,&QPushButton::clicked,this,[this,r]{emit redial(r.uri,false);});
        connect(v,&QPushButton::clicked,this,[this,r]{emit redial(r.uri,true);});
        item->setMinimumHeight(40);
        item->setMaximumHeight(63);
        recent->addWidget(item,1);
    }
    recent->addStretch(0);
}
void Directory::showRecord(Record r) {
    QDialog d(owner);
    d.setWindowTitle("通话详情");
    auto* col=column(&d,24,12);
    auto fields=allFields(r);
    QStringList keys={"对方地址","方向","模式","通话结果","开始时间","接通时间","结束时间","通话时长","最终状态码","结束原因","Call-ID"};
    for (int i=0;i<fields.size();++i) {
        auto* line = row();
        auto* key = label(keys[i],"muted"); key->setFixedWidth(90);
        auto* value = label(fields[i].isEmpty()?"—":fields[i]);
        value->setTextInteractionFlags(Qt::TextSelectableByMouse);
        value->setMaximumWidth(445); value->setWordWrap(true);
        line->addWidget(key); line->addWidget(value,1);
        col->addLayout(line);
    }
    auto* line=row();
    col->addLayout(line);
    auto* remove=tool("delete","删除此条记录");
    auto* addPerson=button("保存联系人","save");
    auto* logs=button("筛选信令","signal","soft");
    logs->setEnabled(!r.callId.isEmpty());
    line->addWidget(remove); line->addStretch(); line->addWidget(addPerson); line->addWidget(logs);
    connect(logs,&QPushButton::clicked,&d,[&]{ d.done(2); });
    connect(addPerson,&QPushButton::clicked,&d,[&]{ d.done(3); });
    connect(remove,&QPushButton::clicked,&d,[&]{ d.done(4); });
    int result=d.exec();
    if (result==2) emit trace(r.callId);
    if (result==3) add(r.uri);
    if (result==4 && confirm(owner,"删除记录","确定删除此条通话记录？")) {
        if (!store.eraseHistory(r.key)) emit message(store.error(),true);
        refresh();
    }
}
void Directory::exportHistory() {
    auto list=filtered();
    if (list.isEmpty()) { emit message("当前没有可导出的通话记录",true); return; }
    auto path=chooseExport(owner,"BUPT-Talk-history");
    if(path.isEmpty()) return;
    QList<QStringList> rows={{"地址","方向","类型","结果","开始时间","接通时间","结束时间","时长","SIP 状态码","结束原因","Call-ID"}};
    for(const auto& r:list) rows << allFields(r);
    QString err;
    if (writeCsv(path,rows,err)) emit message("已导出通话记录",false);
    else emit message(err,true);
}
} // namespace talk
