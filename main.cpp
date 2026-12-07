// Obelus Brauzer — одно приложение, один файл. Qt 6 (Widgets + WebEngineWidgets).
// Рядом с программой лежит icon.jpg (твоя иконка: пропорции сохраняются, углы скругляются).
#include <QtWidgets>
#include <QtWebEngineWidgets>
#include <QtWebEngineCore>
#include <functional>
#include <algorithm>

// ---------- хранилище ----------
static QString dataDir() {
    QString d = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(d);
    return d;
}
static QJsonArray loadArr(const QString& n) {
    QFile f(dataDir() + "/" + n);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).array();
}
static void saveArr(const QString& n, const QJsonArray& a) {
    QFile f(dataDir() + "/" + n);
    if (f.open(QIODevice::WriteOnly)) f.write(QJsonDocument(a).toJson());
}
static QString dataUri(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    return "data:" + mime + ";base64," + f.readAll().toBase64();
}

// ---------- иконка: пропорции сохраняются, только углы скругляются ----------
static QPixmap roundedIcon(int size = 256) {
    QStringList cands = {QCoreApplication::applicationDirPath() + "/icon.jpg", "icon.jpg", "icon.png"};
    QPixmap src;
    for (auto& c : cands) if (src.load(c)) break;
    if (src.isNull()) { src = QPixmap(size, size); src.fill(QColor("#0a3d1a")); }
    src = src.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation); // без обрезки и растяжения
    QPixmap out(src.size());
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHint(QPainter::Antialiasing);
    qreal r = qMin(src.width(), src.height()) * 0.22;   // радиус как у иконок Android/iOS
    QPainterPath path;
    path.addRoundedRect(QRectF(0, 0, src.width(), src.height()), r, r);
    p.setClipPath(path);
    p.drawPixmap(0, 0, src);
    return out;
}

// ---------- страница с перехватом obelus:// ----------
class Page : public QWebEnginePage {
public:
    std::function<void(const QUrl&)> handler;
    using QWebEnginePage::QWebEnginePage;
protected:
    bool acceptNavigationRequest(const QUrl& u, NavigationType t, bool m) override {
        if (u.scheme() == "obelus") { if (handler) handler(u); return false; }
        return QWebEnginePage::acceptNavigationRequest(u, t, m);
    }
};

// ---------- создание аккаунта ----------
class AccountDialog : public QDialog {
public:
    QJsonObject result;
    QString iconData;
    AccountDialog(bool photoAllowed, QWidget* p) : QDialog(p) {
        setWindowTitle("Создать аккаунт Obelus");
        auto* f = new QFormLayout(this);
        auto* lang = new QComboBox;
        lang->addItems({"Русский", "English", "Español", "English (US)", "Français", "日本語", "中文", "한국어", "Қазақша", "العربية", "Svenska", "Deutsch"});
        auto* mail = new QLineEdit; mail->setPlaceholderText("придумай адрес почты");
        auto* app = new QComboBox; app->addItems({"Gmail", "Google", "Outlook", "Yahoo", "Другое"});
        auto* name = new QLineEdit;
        auto* title = new QLineEdit;
        auto* icon = new QPushButton("Выбрать иконку");
        icon->setEnabled(photoAllowed);
        if (!photoAllowed) icon->setToolTip("Нет доступа к фото");
        auto* aip = new QLabel(genAip());
        aip->setTextInteractionFlags(Qt::TextSelectableByMouse);
        auto* save = new QPushButton("Сохранить");
        f->addRow("Язык", lang); f->addRow("Почта", mail); f->addRow("Приложение", app);
        f->addRow("Имя", name); f->addRow("Название", title); f->addRow("Иконка", icon);
        f->addRow("AIP", aip); f->addRow(save);
        connect(icon, &QPushButton::clicked, this, [=] {
            QString fn = QFileDialog::getOpenFileName(this, "Иконка", {}, "Images (*.png *.jpg *.jpeg)");
            if (!fn.isEmpty()) { iconData = dataUri(fn); icon->setText(QFileInfo(fn).fileName()); }
        });
        connect(save, &QPushButton::clicked, this, [=] {
            if (mail->text().trimmed().isEmpty() || name->text().trimmed().isEmpty()) {
                QMessageBox::warning(this, "Obelus", "Заполни почту и имя."); return;
            }
            result = {{"lang", lang->currentText()}, {"mail", mail->text().trimmed()},
                      {"app", app->currentText()}, {"name", name->text().trimmed()},
                      {"title", title->text().trimmed()}, {"icon", iconData}, {"aip", aip->text()}};
            accept();
        });
    }
    static QString genAip() {   // 3 буквы + 9 цифр + 5 спецзнаков, перемешаны
        auto* r = QRandomGenerator::global();
        QString L = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz", D = "0123456789", S = "!@#$%^&*?+=-_";
        QString s;
        for (int i = 0; i < 3; i++) s += L[r->bounded(L.size())];
        for (int i = 0; i < 9; i++) s += D[r->bounded(D.size())];
        for (int i = 0; i < 5; i++) s += S[r->bounded(S.size())];
        std::shuffle(s.begin(), s.end(), *r);
        return s;
    }
};

// ---------- конструктор сайтов ----------
class SiteEditor : public QDialog {
    QLineEdit *title, *topics; QComboBox* ext; QListWidget* list; QString cover; QPushButton* coverBtn;
    void addItem(const QJsonObject& b) {
        static QMap<QString, QString> n = {{"link", "Ссылка"}, {"download", "Скачать файл"}, {"image", "Картинка"},
                                           {"text", "Текст"}, {"divider", "Разделитель"}, {"space", "Пробел"}};
        auto* it = new QListWidgetItem(n[b["type"].toString()] + (b["label"].toString().isEmpty() ? "" : ": " + b["label"].toString()));
        it->setData(Qt::UserRole, b);
        list->addItem(it);
    }
public:
    QJsonObject site;
    SiteEditor(QJsonObject s, QWidget* p) : QDialog(p), site(s) {
        bool edit = s.contains("id");
        setWindowTitle("Obelus Sites"); resize(560, 640);
        auto* l = new QVBoxLayout(this);
        title = new QLineEdit(s["title"].toString()); title->setPlaceholderText("Название сайта");
        ext = new QComboBox;
        ext->addItem(".o", ".o"); ext->addItem(".bour", ".bour"); ext->addItem(".bpi", ".bpi");
        ext->addItem(".frtm — Federal Rent Test MediaPortal", ".frtm");
        int ei = ext->findData(s["ext"].toString()); if (ei >= 0) ext->setCurrentIndex(ei);
        topics = new QLineEdit(s["topics"].toVariant().toStringList().join(", "));
        topics->setPlaceholderText("темы через запятую (максимум 5)");
        cover = s["cover"].toString();
        coverBtn = new QPushButton(cover.isEmpty() ? "Обложка сайта (обязательно)" : "Обложка выбрана ✓");
        list = new QListWidget;
        for (auto v : s["blocks"].toArray()) addItem(v.toObject());
        l->addWidget(title); l->addWidget(ext); l->addWidget(topics); l->addWidget(coverBtn); l->addWidget(list, 1);

        auto* row = new QGridLayout; l->addLayout(row);
        auto add = [=](const QString& txt, int i, std::function<void()> fn) {
            auto* b = new QPushButton(txt); row->addWidget(b, i / 3, i % 3); connect(b, &QPushButton::clicked, this, fn);
        };
        add("+ Ссылка", 0, [=] {
            QString t = QInputDialog::getText(this, "Ссылка", "Текст кнопки:"); if (t.isEmpty()) return;
            QString u = QInputDialog::getText(this, "Ссылка", "URL (например YouTube):"); if (u.isEmpty()) return;
            addItem({{"type", "link"}, {"label", t}, {"value", u}});
        });
        add("+ Скачать файл", 1, [=] {
            QString fn = QFileDialog::getOpenFileName(this, "Файл"); if (fn.isEmpty()) return;
            QString t = QInputDialog::getText(this, "Скачать", "Текст кнопки:", QLineEdit::Normal, "Скачать");
            addItem({{"type", "download"}, {"label", t}, {"value", dataUri(fn)}, {"file", QFileInfo(fn).fileName()}});
        });
        add("+ Картинка", 2, [=] {
            QString fn = QFileDialog::getOpenFileName(this, "Картинка", {}, "Images (*.png *.jpg *.jpeg *.gif *.webp)");
            if (!fn.isEmpty()) addItem({{"type", "image"}, {"label", QFileInfo(fn).fileName()}, {"value", dataUri(fn)}});
        });
        add("+ Текст", 3, [=] {
            QString t = QInputDialog::getMultiLineText(this, "Текст", "Текстовое поле:");
            if (!t.isEmpty()) addItem({{"type", "text"}, {"label", t.left(30)}, {"value", t}});
        });
        add("+ Разделитель", 4, [=] { addItem({{"type", "divider"}}); });
        add("+ Пробел", 5, [=] { addItem({{"type", "space"}}); });
        add("Удалить выбранное", 6, [=] { delete list->takeItem(list->currentRow()); });

        auto* ok = new QPushButton(edit ? "Обновить" : "Опубликовать");
        l->addWidget(ok);
        connect(coverBtn, &QPushButton::clicked, this, [=] {
            QString fn = QFileDialog::getOpenFileName(this, "Обложка", {}, "Images (*.png *.jpg *.jpeg)");
            if (!fn.isEmpty()) { cover = dataUri(fn); coverBtn->setText("Обложка выбрана ✓"); }
        });
        connect(ok, &QPushButton::clicked, this, [=] {
            QStringList tp; for (auto& t : topics->text().split(',', Qt::SkipEmptyParts)) tp << t.trimmed();
            if (title->text().trimmed().isEmpty()) { QMessageBox::warning(this, "Obelus", "Впиши название."); return; }
            if (cover.isEmpty()) { QMessageBox::warning(this, "Obelus", "Обложка обязательна."); return; }
            if (tp.size() > 5) { QMessageBox::warning(this, "Obelus", "Тем максимум 5."); return; }
            QJsonArray blocks;
            for (int i = 0; i < list->count(); i++) blocks << list->item(i)->data(Qt::UserRole).toJsonObject();
            QString slug = title->text().toLower().replace(QRegularExpression("[^\\p{L}\\p{N}]+"), "-");
            slug.remove(QRegularExpression("^-+|-+$"));
            QString e = ext->currentData().toString();
            site["id"] = s.contains("id") ? s["id"].toString() : QUuid::createUuid().toString(QUuid::Id128).left(8);
            site["title"] = title->text().trimmed(); site["ext"] = e; site["address"] = slug + e;
            site["topics"] = QJsonArray::fromStringList(tp); site["cover"] = cover; site["blocks"] = blocks;
            accept();
        });
    }
};

// ---------- главное окно ----------
class MainWin : public QWidget {
    QWebEngineView* view; Page* page; QLineEdit *exact, *fuzzy; QPushButton *accBtn, *sitesBtn, *setBtn;
    QSettings st{"Obelus", "Brauzer"};

    static QString css() {
        return "<meta charset=utf-8><style>body{background:#050a06;color:#c8ffd4;font-family:sans-serif;margin:0;padding:24px}"
               "a{color:#58ff8a}.g{display:grid;grid-template-columns:repeat(auto-fill,170px);gap:16px}"
               ".c{background:#0b1f10;border-radius:16px;overflow:hidden;text-decoration:none;color:#c8ffd4;display:block}"
               ".c img{width:100%;height:110px;object-fit:cover}.c div{padding:8px 10px}"
               ".plus{display:flex;align-items:center;justify-content:center;font-size:60px;height:150px;color:#58ff8a}"
               ".b{display:block;margin:10px 0;padding:14px;border-radius:12px;background:#124d22;color:#fff;text-align:center;text-decoration:none}"
               "img.p{max-width:100%;border-radius:12px}</style>";
    }
    void show(const QString& html) {
        QFile f(QDir::tempPath() + "/obelus_page.html");
        if (f.open(QIODevice::WriteOnly)) f.write((css() + html).toUtf8());
        f.close();
        view->load(QUrl::fromLocalFile(f.fileName()));
    }
    QJsonObject find(const QString& id) { for (auto v : loadArr("sites.json")) if (v.toObject()["id"] == id) return v.toObject(); return {}; }
    void home() {
        QString h = "<h2>Obelus Brauzer</h2><div class=g><a class='c plus' href='obelus://new'>+</a>";
        for (auto v : loadArr("sites.json")) {
            auto s = v.toObject();
            h += "<a class=c href='obelus://open/" + s["id"].toString() + "'><img src='" + s["cover"].toString() + "'><div>" +
                 s["title"].toString().toHtmlEscaped() + "<br><small>" + s["address"].toString().toHtmlEscaped() + "</small></div></a>";
        }
        show(h + "</div>");
    }
    void openSite(const QJsonObject& s) {
        QString h = "<a href='obelus://home'>← Главная</a> · <a href='obelus://edit/" + s["id"].toString() + "'>Изменить</a>"
                    "<h1>" + s["title"].toString().toHtmlEscaped() + "</h1>";
        for (auto v : s["blocks"].toArray()) {
            auto b = v.toObject(); QString t = b["type"].toString(), val = b["value"].toString(), lb = b["label"].toString().toHtmlEscaped();
            if (t == "link") h += "<a class=b href='" + val.toHtmlEscaped() + "'>" + lb + "</a>";
            else if (t == "download") h += "<a class=b download='" + b["file"].toString().toHtmlEscaped() + "' href='" + val + "'>" + lb + "</a>";
            else if (t == "image") h += "<img class=p src='" + val + "'>";
            else if (t == "text") h += "<p>" + val.toHtmlEscaped().replace("\n", "<br>") + "</p>";
            else if (t == "divider") h += "<hr>";
            else if (t == "space") h += "<div style='height:30px'></div>";
        }
        show(h);
    }
    void editor(QJsonObject s) {
        if (loadArr("accounts.json").isEmpty()) { QMessageBox::information(this, "Obelus", "Сначала создай аккаунт (кнопка слева сверху)."); return; }
        SiteEditor d(s, this);
        if (d.exec() != QDialog::Accepted) return;
        QJsonArray arr = loadArr("sites.json"), out; bool done = false;
        for (auto v : arr) { if (v.toObject()["id"] == d.site["id"]) { out << d.site; done = true; } else out << v; }
        if (!done) out << d.site;
        saveArr("sites.json", out); home();
    }
    void search(const QString& q) {
        QString h = "<a href='obelus://home'>← Главная</a><h2>Результаты: " + q.toHtmlEscaped() + "</h2><div class=g>";
        int n = 0;
        for (auto v : loadArr("sites.json")) {
            auto s = v.toObject(); QString hay = s["title"].toString() + " " + s["topics"].toVariant().toStringList().join(" ");
            bool hit = false;
            for (auto& w : q.split(' ', Qt::SkipEmptyParts)) if (hay.contains(w, Qt::CaseInsensitive)) hit = true;
            if (!hit) continue;
            n++;
            h += "<a class=c href='obelus://open/" + s["id"].toString() + "'><img src='" + s["cover"].toString() + "'><div>" +
                 s["title"].toString().toHtmlEscaped() + "</div></a>";
        }
        h += "</div>"; if (!n) h += "<p>Пока ничего не найдено.</p>";
        show(h);
    }
    void settings() {
        QDialog d(this); d.setWindowTitle("Настройки"); d.resize(480, 380);
        auto* l = new QVBoxLayout(&d); auto* tabs = new QTabWidget; l->addWidget(tabs);
        tabs->addTab(new QLabel("Obelus Brauzer 1.0"), "Общие");
        if (st.value("perm_settings", false).toBool()) {
            auto* w = new QWidget; auto* wl = new QVBoxLayout(w); auto* lst = new QListWidget; auto* del = new QPushButton("Удалить выбранный");
            wl->addWidget(lst); wl->addWidget(del);
            auto fill = [=] { lst->clear(); for (auto v : loadArr("accounts.json")) { auto a = v.toObject();
                lst->addItem(a["name"].toString() + " — " + a["mail"].toString() + " (" + a["app"].toString() + ")  AIP: " + a["aip"].toString()); } };
            fill();
            connect(del, &QPushButton::clicked, &d, [=] { int r = lst->currentRow(); if (r < 0) return;
                auto a = loadArr("accounts.json"); a.removeAt(r); saveArr("accounts.json", a); fill(); });
            tabs->addTab(w, "Obelus Brauzer аккаунты");
        }
        d.exec();
    }
    void askPermissions() {
        if (st.value("asked", false).toBool()) return;
        auto ask = [&](const QString& key, const QString& t) {
            st.setValue(key, QMessageBox::question(this, "Разрешения", t) == QMessageBox::Yes);
        };
        ask("perm_notify", "Разрешить управлять уведомлениями (отправлять уведомления)?");
        ask("perm_photo", "Разрешить доступ к фото?");
        ask("perm_settings", "Разрешить доступ к изменению настроек?\n(добавит вкладку «Obelus Brauzer аккаунты»)");
        st.setValue("asked", true);
    }
public:
    MainWin() {
        setWindowTitle("Obelus Brauzer"); setWindowIcon(QIcon(roundedIcon()));
        resize(1100, 760);
        setStyleSheet("QWidget{background:#050a06;color:#c8ffd4}QLineEdit{background:#0b1f10;border:1px solid #1d6b34;border-radius:12px;padding:6px 10px}"
                      "QPushButton{background:#124d22;border-radius:12px;padding:8px 12px}QPushButton:hover{background:#1a7a35}");
        auto* v = new QVBoxLayout(this); auto* top = new QHBoxLayout; v->addLayout(top);
        accBtn = new QPushButton("Создать аккаунт");
        exact = new QLineEdit; exact->setPlaceholderText("Точный адрес"); exact->setFixedHeight(26);
        fuzzy = new QLineEdit; fuzzy->setPlaceholderText("Поиск по теме или примерно…");
        auto* mid = new QVBoxLayout; mid->addWidget(exact); mid->addWidget(fuzzy);
        sitesBtn = new QPushButton(" Obelus Brauzer sites"); sitesBtn->setIcon(QIcon(roundedIcon(64)));
        setBtn = new QPushButton("⚙");
        top->addWidget(accBtn); top->addLayout(mid, 1); top->addWidget(sitesBtn); top->addWidget(setBtn);
        view = new QWebEngineView; page = new Page(view); view->setPage(page); v->addWidget(view, 1);
        page->handler = [this](const QUrl& u) {
            QString host = u.host(), id = u.path().mid(1);
            if (host == "home") home();
            else if (host == "new") editor({});
            else if (host == "open") openSite(find(id));
            else if (host == "edit") editor(find(id));
        };
        connect(view->page()->profile(), &QWebEngineProfile::downloadRequested, this, [](QWebEngineDownloadRequest* d) {
            d->setDownloadDirectory(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation)); d->accept(); });
        connect(accBtn, &QPushButton::clicked, this, [this] {
            AccountDialog d(st.value("perm_photo", false).toBool(), this);
            if (d.exec() == QDialog::Accepted) { auto a = loadArr("accounts.json"); a << d.result; saveArr("accounts.json", a); }
        });
        connect(sitesBtn, &QPushButton::clicked, this, [this] { editor({}); });
        connect(setBtn, &QPushButton::clicked, this, [this] { settings(); });
        connect(exact, &QLineEdit::returnPressed, this, [this] {
            QString q = exact->text().trimmed();
            for (auto v : loadArr("sites.json")) if (v.toObject()["address"].toString().compare(q, Qt::CaseInsensitive) == 0) { openSite(v.toObject()); return; }
            view->load(QUrl::fromUserInput(q));
        });
        connect(fuzzy, &QLineEdit::returnPressed, this, [this] { search(fuzzy->text().trimmed()); });
        home();
        QTimer::singleShot(300, this, [this] { askPermissions(); });
    }
};

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("ObelusBrauzer");
    MainWin w; w.show();
    return app.exec();
}

/* Сборка (CMakeLists.txt):
cmake_minimum_required(VERSION 3.16)
project(ObelusBrauzer)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Widgets WebEngineWidgets)
add_executable(ObelusBrauzer main.cpp)
target_link_libraries(ObelusBrauzer Qt6::Widgets Qt6::WebEngineWidgets)
*/
