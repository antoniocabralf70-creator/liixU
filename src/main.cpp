// PurpleU - front-end roxo (estilo Steam, mais arredondado) para o núcleo do Cemu.
#include <QApplication>
#include <QMainWindow>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFileDialog>
#include <QDialog>
#include <QSettings>
#include <QDirIterator>
#include <QFileInfo>
#include <QProcess>
#include <QPainter>
#include <QLinearGradient>
#include <QMessageBox>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QDir>

static const char *QSS = R"(
* { font-family: 'Inter','Noto Sans',sans-serif; font-size: 14px; color: #e9e1f7; }
QMainWindow, QDialog { background: #150f20; }
#sidebar { background: #1d1430; border-radius: 22px; }
#logo { font-size: 22px; font-weight: 800; color: #b794ff; padding: 8px; }
#title { font-size: 20px; font-weight: 700; }
QLineEdit { background: #261a3b; border: 2px solid transparent; border-radius: 16px; padding: 10px 16px; }
QLineEdit:focus { border-color: #8b5cf6; }
QListWidget { background: transparent; border: none; outline: none; }
#games::item { background: #2a1c40; border-radius: 20px; margin: 8px; padding: 10px; }
#games::item:hover { background: #38255a; }
#games::item:selected { background: #5b34b8; border: 2px solid #a78bfa; }
#nav::item { border-radius: 14px; padding: 12px 14px; margin: 3px 0; }
#nav::item:hover { background: #2c1f45; }
#nav::item:selected { background: #7c4dff; color: white; }
QPushButton { background: #2f2148; border-radius: 16px; padding: 10px 18px; font-weight: 600; }
QPushButton:hover { background: #3d2b60; }
#play { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #8b5cf6, stop:1 #c084fc);
        color: white; font-size: 16px; font-weight: 800; padding: 12px 34px; border-radius: 20px; }
#play:hover { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 #9d74ff, stop:1 #d3a1ff); }
#bar { background: #1d1430; border-radius: 22px; }
QScrollBar:vertical { background: transparent; width: 12px; margin: 4px; }
QScrollBar::handle:vertical { background: #4a3578; border-radius: 6px; min-height: 30px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
)";

static QPixmap cover(const QString &name) {
    QPixmap pm(180, 220);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    uint h = qHash(name);
    QColor a = QColor::fromHsv(255 + (h % 50), 180, 190);
    QColor b = QColor::fromHsv(270 + ((h >> 8) % 40), 200, 90);
    QLinearGradient g(0, 0, 180, 220);
    g.setColorAt(0, a); g.setColorAt(1, b);
    p.setBrush(g); p.setPen(Qt::NoPen);
    p.drawRoundedRect(pm.rect(), 18, 18);
    p.setPen(QColor(255, 255, 255, 230));
    QFont f; f.setPointSize(54); f.setBold(true); p.setFont(f);
    p.drawText(pm.rect(), Qt::AlignCenter, name.left(1).toUpper());
    return pm;
}

class Window : public QMainWindow {
    QSettings s{"PurpleU", "PurpleU"};
    QListWidget *grid, *nav;
    QLineEdit *search;
    QLabel *status;
public:
    Window() {
        setWindowTitle("PurpleU");
        resize(1200, 760);
        auto *root = new QWidget; setCentralWidget(root);
        auto *h = new QHBoxLayout(root); h->setContentsMargins(14, 14, 14, 14); h->setSpacing(14);

        auto *side = new QWidget; side->setObjectName("sidebar"); side->setFixedWidth(220);
        auto *sv = new QVBoxLayout(side); sv->setContentsMargins(14, 14, 14, 14);
        auto *logo = new QLabel("◆ PurpleU"); logo->setObjectName("logo"); sv->addWidget(logo);
        nav = new QListWidget; nav->setObjectName("nav");
        nav->addItems({"Biblioteca", "Favoritos", "Recentes"});
        nav->setCurrentRow(0); sv->addWidget(nav);
        auto *cfg = new QPushButton("⚙  Configurações"); sv->addWidget(cfg);
        h->addWidget(side);

        auto *main = new QVBoxLayout; main->setSpacing(12);
        auto *top = new QHBoxLayout;
        auto *t = new QLabel("Biblioteca"); t->setObjectName("title"); top->addWidget(t);
        top->addStretch();
        search = new QLineEdit; search->setPlaceholderText("🔍  Buscar jogos..."); search->setFixedWidth(320);
        top->addWidget(search); main->addLayout(top);

        grid = new QListWidget; grid->setObjectName("games");
        grid->setViewMode(QListView::IconMode); grid->setIconSize({180, 220});
        grid->setResizeMode(QListView::Adjust); grid->setMovement(QListView::Static);
        grid->setWordWrap(true); grid->setGridSize({214, 290});
        main->addWidget(grid, 1);

        auto *bar = new QWidget; bar->setObjectName("bar");
        auto *bh = new QHBoxLayout(bar); bh->setContentsMargins(20, 12, 20, 12);
        status = new QLabel("Nenhum jogo selecionado"); bh->addWidget(status); bh->addStretch();
        auto *play = new QPushButton("▶  JOGAR"); play->setObjectName("play"); bh->addWidget(play);
        main->addWidget(bar);
        h->addLayout(main, 1);

        connect(cfg, &QPushButton::clicked, this, &Window::settings);
        connect(search, &QLineEdit::textChanged, this, &Window::filter);
        connect(play, &QPushButton::clicked, this, &Window::launch);
        connect(grid, &QListWidget::itemDoubleClicked, this, &Window::launch);
        connect(grid, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *i) {
            status->setText(i ? i->text() : "Nenhum jogo selecionado"); });
        scan();
    }
    void scan() {
        grid->clear();
        QString dir = s.value("games").toString();
        if (dir.isEmpty()) return;
        QDirIterator it(dir, {"*.wua", "*.wud", "*.wux", "*.rpx"}, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QString path = it.next();
            QString name = QFileInfo(path).completeBaseName();
            auto *i = new QListWidgetItem(QIcon(cover(name)), name);
            i->setData(Qt::UserRole, path); i->setTextAlignment(Qt::AlignHCenter);
            grid->addItem(i);
        }
    }
    void filter(const QString &q) {
        for (int i = 0; i < grid->count(); ++i)
            grid->item(i)->setHidden(!grid->item(i)->text().contains(q, Qt::CaseInsensitive));
    }
    void settings() {
        QDialog d(this); d.setWindowTitle("Configurações"); d.setMinimumWidth(520);
        auto *v = new QVBoxLayout(&d);
        auto *cemu = new QLineEdit(s.value("cemu").toString());
        auto *games = new QLineEdit(s.value("games").toString());
        auto *b1 = new QPushButton("Escolher executável do Cemu");
        auto *b2 = new QPushButton("Escolher pasta dos jogos");
        auto *ok = new QPushButton("Salvar");
        v->addWidget(new QLabel("Cemu:")); v->addWidget(cemu); v->addWidget(b1);
        v->addWidget(new QLabel("Pasta dos jogos:")); v->addWidget(games); v->addWidget(b2);
        v->addWidget(ok);
        connect(b1, &QPushButton::clicked, &d, [&] { auto f = QFileDialog::getOpenFileName(&d, "Cemu"); if (!f.isEmpty()) cemu->setText(f); });
        connect(b2, &QPushButton::clicked, &d, [&] { auto f = QFileDialog::getExistingDirectory(&d, "Jogos"); if (!f.isEmpty()) games->setText(f); });
        connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
        if (d.exec()) { s.setValue("cemu", cemu->text()); s.setValue("games", games->text()); scan(); }
    }
    void launch() {
        auto *i = grid->currentItem(); if (!i) return;
        // Ordem: caminho definido pelo usuário > Cemu embutido (AppImage/pasta do app) > PATH
        QString cemu = s.value("cemu").toString();
        if (cemu.isEmpty() || !QFileInfo::exists(cemu)) {
            cemu.clear();
            for (const char *n : {"Cemu", "Cemu_release"}) {
                QString c = QDir(QCoreApplication::applicationDirPath()).filePath(n);
                if (QFileInfo(c).isExecutable()) { cemu = c; break; }
            }
        }
        if (cemu.isEmpty()) cemu = QStandardPaths::findExecutable("Cemu");
        if (cemu.isEmpty()) { QMessageBox::warning(this, "PurpleU", "Defina o executável do Cemu em Configurações."); return; }

        QProcess p;
        p.setProgram(cemu);
        p.setArguments({"-g", i->data(Qt::UserRole).toString(), "-f"});
        // No AppImage o Cemu (GTK/wx) precisa de locale neutro, como no AppImage oficial
        if (qEnvironmentVariableIsSet("APPIMAGE")) {
            auto env = QProcessEnvironment::systemEnvironment();
            env.insert("LC_ALL", "C");
            p.setProcessEnvironment(env);
        }
        p.startDetached();
    }
};

int main(int argc, char **argv) {
    QApplication a(argc, argv);
    a.setStyleSheet(QSS);
    Window w; w.show();
    return a.exec();
}
