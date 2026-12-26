#include <QtWidgets>
#include <QtNetwork>
#include <functional>
#include <utility>
#include "preview.h"
#ifdef Q_OS_WIN
#include "web_reader.h"
#endif

namespace {
constexpr auto BaseUrl = "https://wanandroid.com/";
constexpr int ArticleRole = Qt::UserRole;

QString plain(QString source)
{
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    source.remove(tags);
    return QTextDocumentFragment::fromHtml(source.replace('<', "&lt;")).toPlainText().trimmed();
}

class WanApi : public QObject {
public:
    using Success = std::function<void(QJsonValue)>;
    using Failure = std::function<void(QString)>;

    void request(const QString &path, const QUrlQuery &query, bool post,
                 Success success, Failure failure)
    {
        QUrl url = QUrl(QString::fromLatin1(BaseUrl)).resolved(QUrl(path));
        if (!post) url.setQuery(query);
        QNetworkRequest req(url);
        req.setTransferTimeout(12000);
        req.setHeader(QNetworkRequest::UserAgentHeader, "WanAndroid-Qt/0.1");
        req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::SameOriginRedirectPolicy);
        QNetworkReply *reply;
        if (post) {
            req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
            // Encode form values independently, including literal '+'.
            QByteArray body;
            for (const auto &[key, value] : query.queryItems(QUrl::FullyDecoded)) {
                if (!body.isEmpty()) body += '&';
                body += QUrl::toPercentEncoding(key) + '=' + QUrl::toPercentEncoding(value);
            }
            reply = network.post(req, body);
        } else {
            reply = network.get(req);
        }
        connect(reply, &QNetworkReply::finished, this,
                [reply, success = std::move(success), failure = std::move(failure)] {
            reply->deleteLater();
            if (reply->error() != QNetworkReply::NoError) {
                failure(reply->errorString());
                return;
            }
            QJsonParseError error;
            const auto document = QJsonDocument::fromJson(reply->readAll(), &error);
            const auto object = document.object();
            if (error.error != QJsonParseError::NoError || !object.contains("errorCode")) {
                failure(QStringLiteral("服务返回了无法识别的数据"));
            } else if (object.value("errorCode").toInt(-1) != 0) {
                failure(object.value("errorMsg").toString(QStringLiteral("请求失败")));
            } else {
                success(object.value("data"));
            }
        });
    }

    void clearSession() { network.setCookieJar(new QNetworkCookieJar); }

private:
    QNetworkAccessManager network;
};

enum class Section { Home, Tree, Projects, Navigation, Search, Mine };

class Window : public QMainWindow {
public:
    Window()
    {
        setWindowTitle("玩 Android");
        setWindowIcon(Ui::logo());
        resize(1240, 840);
        setMinimumSize(770, 520);
        auto *body = new QWidget;
        body->setObjectName("workspace");
        pages = new QStackedWidget;
        setCentralWidget(pages);
        pages->addWidget(body);
        auto *layout = new QHBoxLayout(body);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        auto *rail = new QWidget;
        rail->setObjectName("rail");
        rail->setFixedWidth(198);
        layout->addWidget(rail);
        auto *side = new QVBoxLayout(rail);
        side->setContentsMargins(15, 26, 15, 24);
        side->setSpacing(7);
        auto *brand = new QHBoxLayout;
        auto *logo = new QLabel;
        logo->setFixedSize(36, 36);
        logo->setScaledContents(true);
        logo->setPixmap(Ui::logo());
        auto *wordmark = new QLabel("WanAndroid");
        wordmark->setStyleSheet("font: bold 17px 'Segoe UI'; color:#f2f8ff");
        brand->setContentsMargins(8, 0, 0, 0);
        brand->addWidget(logo);
        brand->addWidget(wordmark, 1);
        side->addLayout(brand);
        side->addSpacing(24);
        auto *explore = new QLabel("内容探索");
        explore->setObjectName("caption");
        side->addWidget(explore);
        side->addSpacing(3);
        const QStringList icons = {"home", "layers", "projects", "discover", "search", "user"};
        const QStringList labels = {"首页", "知识体系", "开源项目", "网站导航", "搜索", "我的"};
        for (int i = 0; i < labels.size(); ++i) {
            if (i == static_cast<int>(Section::Mine)) {
                topics = new QWidget;
                auto *links = new QVBoxLayout(topics);
                links->setContentsMargins(0, 22, 0, 0);
                links->setSpacing(4);
                auto *quick = new QLabel("快捷搜索");
                quick->setObjectName("caption");
                links->addWidget(quick);
                links->addSpacing(7);
                const QStringList names = {"Kotlin", "Compose", "Flutter", "AI"};
                const QStringList colors = {"#df9cff", "#64f4c9", "#71c3ff", "#ffaf78"};
                for (int j = 0; j < names.size(); ++j) {
                    const auto term = names.at(j);
                    auto *topic = new QPushButton("   " + term);
                    topic->setObjectName("topic");
                    QPixmap mark(22,22);
                    mark.fill(Qt::transparent);
                    QPainter painter(&mark);
                    painter.setRenderHint(QPainter::Antialiasing);
                    painter.setPen(Qt::NoPen);
                    painter.setBrush(QColor(colors[j]));
                    painter.drawEllipse(QPoint(11,11), 7, 7);
                    painter.end();
                    topic->setIcon(mark);
                    topic->setIconSize({12,12});
                    connect(topic, &QPushButton::clicked, this, [this, term] {
                        query.setText(term);
                        search();
                    });
                    links->addWidget(topic);
                }
                side->addWidget(topics);
                side->addStretch();
#ifdef Q_OS_WIN
                linkMode.setObjectName("linkMode");
                linkMode.setAccessibleName("链接打开方式");
                linkMode.setToolTip("选择文章和推荐链接的默认打开方式");
                linkMode.addItems({"系统浏览器打开", "应用内打开"});
                linkMode.setCurrentIndex(settings.value("openInside", false).toBool() ? 1 : 0);
                side->addWidget(&linkMode);
                connect(&linkMode, &QComboBox::currentIndexChanged, this, [this](int mode) {
                    settings.setValue("openInside", mode == 1);
                    settings.sync();
                    updateLinkLabels();
                });
#endif
            }
            auto *button = new QPushButton("   " + labels[i]);
            button->setObjectName("nav");
            button->setFixedHeight(45);
            button->setCheckable(true);
            QIcon icon;
            icon.addPixmap(Ui::symbol(icons[i], QColor("#9baecc")), QIcon::Normal, QIcon::Off);
            icon.addPixmap(Ui::symbol(icons[i], QColor("#6cf2d0")), QIcon::Normal, QIcon::On);
            button->setIcon(icon);
            button->setIconSize({20, 20});
            tabGroup.addButton(button, i);
            side->addWidget(button);
        }
        connect(&tabGroup, &QButtonGroup::idClicked, this,
                [this](int index) { switchTo(static_cast<Section>(index)); });

        auto *column = new QVBoxLayout;
        column->setContentsMargins(28, 22, 28, 16);
        column->setSpacing(14);
        layout->addLayout(column, 1);
        auto *top = new QHBoxLayout;
        title.setObjectName("title");
        top->addWidget(&title);
        top->addStretch();
        query.setMinimumWidth(190);
        query.setMaximumWidth(370);
        query.addAction(QIcon(Ui::symbol("search")), QLineEdit::LeadingPosition);
        query.setClearButtonEnabled(true);
        query.setPlaceholderText("搜索文章、项目或关键词");
        query.setToolTip("搜索  Ctrl+K");
        auto *shortcut = new QShortcut(QKeySequence("Ctrl+K"), body);
        shortcut->setContext(Qt::WidgetWithChildrenShortcut);
        connect(shortcut, &QShortcut::activated, &query, [this] { preview->hide(); query.setFocus(); query.selectAll(); });
        top->addWidget(&query, 2);
        searchButton.setObjectName("primary");
        searchButton.setFixedWidth(75);
        top->addWidget(&searchButton);
        column->addLayout(top);
        column->addWidget(&banner);

        auto *card = new QWidget;
        card->setObjectName("feed");
        column->addWidget(card, 1);
        auto *feed = new QVBoxLayout(card);
        feed->setContentsMargins(0, 0, 0, 0);
        feed->setSpacing(4);
        auto *toolbar = new QHBoxLayout;
        toolbar->setContentsMargins(9, 0, 6, 0);
        heading.setObjectName("heading");
        toolbar->addWidget(&heading);
        choices.setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        choices.setMinimumContentsLength(8);
        choices.setMaximumWidth(400);
        choices.setView(new QListView);
        toolbar->addWidget(&choices, 2);
        toolbar->addStretch();
        accountButton.setObjectName("primary");
        toolbar->addWidget(&accountButton);
        toolbar->addWidget(&registerButton);
        refresh.setObjectName("flat");
        refresh.setIcon(Ui::symbol("refresh"));
        toolbar->addWidget(&refresh);
        tiles.setObjectName("mode");
        tiles.setIcon(Ui::symbol("grid", QColor("#74efd1")));
        tiles.setToolTip("封面视图");
        tiles.setAccessibleName("封面视图");
        tiles.setCheckable(true);
        tiles.setChecked(true);
        toolbar->addWidget(&tiles);
        density.setObjectName("mode");
        density.setToolTip("切换紧凑列表");
        density.setAccessibleName("切换紧凑列表");
        density.setIcon(Ui::symbol("list"));
        density.setCheckable(true);
        toolbar->addWidget(&density);
        feed->addLayout(toolbar);

        topics->setVisible(height() >= 730);
        rows.setObjectName("articleList");
        delegate = new Ui::ArticleDelegate(&rows);
        rows.cards = delegate;
        rows.setItemDelegate(delegate);
        rows.setSelectionMode(QAbstractItemView::SingleSelection);
        rows.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        rows.setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        rows.setMouseTracking(true);
        rows.viewport()->installEventFilter(this);
        rows.setUniformItemSizes(true);
        emptyArt.setAlignment(Qt::AlignHCenter | Qt::AlignBottom);
        emptyArt.setPixmap(Ui::logo().scaled(72, 72, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        feed->addWidget(&emptyArt, 1);
        empty.setObjectName("empty");
        empty.setAlignment(Qt::AlignCenter);
        empty.setTextFormat(Qt::PlainText);
        empty.setWordWrap(true);
        feed->addWidget(&empty, 1);
        feed->addWidget(&rows, 1);
        auto *footer = new QHBoxLayout;
        footer->setContentsMargins(10, 0, 5, 0);
        status.setTextFormat(Qt::PlainText);
        status.setObjectName("status");
        status.setWordWrap(true);
        footer->addWidget(&status, 1);
        footer->addWidget(&retry);
        footer->addWidget(&more);
        feed->addLayout(footer);
        connect(&tiles, &QPushButton::clicked, this, [this] {
            density.setChecked(false);
            tiles.setChecked(true);
        });
        connect(&density, &QPushButton::toggled, this, [this](bool compact) {
            tiles.setChecked(!compact);
            density.setIcon(Ui::symbol("list", QColor(compact ? "#74efd1" : "#93a3c0")));
            tiles.setIcon(Ui::symbol("grid", QColor(compact ? "#93a3c0" : "#74efd1")));
            delegate->compact = compact;
            rows.arrange();
            rows.viewport()->update();
        });
        preview = new Ui::Preview(body);
        preview->viewArticle = [this](int row) {
            auto *entry = rows.item(row);
            if (!entry) return;
            rows.setCurrentItem(entry);
            previewIndex = rows.currentIndex();
            const auto data = previewIndex.data(ArticleRole).toJsonObject();
            preview->present(previewIndex, plain(data.value("desc").toString()));
        };
#ifdef Q_OS_WIN
        preview->alternateButton()->show();
        connect(preview->alternateButton(), &QPushButton::clicked, this,
                [this] { openLink(preview->url, true); });
        updateLinkLabels();
#endif
        connect(preview->openButton(), &QPushButton::clicked, this, [this] { openLink(preview->url); });
        singleClick.setSingleShot(true);
        connect(&singleClick, &QTimer::timeout, this, [this] {
            if (previewIndex.isValid() && rows.currentIndex() == previewIndex) {
                preview->viewArticle(previewIndex.row());
            }
        });
        connect(&rows, &QListWidget::itemClicked, this, [this](QListWidgetItem *) {
            previewIndex = rows.currentIndex();
            singleClick.start(qBound(180, QApplication::doubleClickInterval(), 400));
        });
        connect(&rows, &QListWidget::itemActivated, this, [this](QListWidgetItem *item) {
            singleClick.stop();
            openLink(item->data(ArticleRole).toJsonObject().value("link").toString());
        });
        auto *save = new QShortcut(QKeySequence("Ctrl+D"), &rows);
        connect(save, &QShortcut::activated, this, [this] { saveCurrent(); });
        for (auto *button : body->findChildren<QAbstractButton *>())
            button->setCursor(Qt::PointingHandCursor);
        connect(&choices, &QComboBox::currentIndexChanged, this, [this](int index) { choose(index); });
        connect(&query, &QLineEdit::textEdited, this, [this](const QString &text) {
            if (text.isEmpty() && section == Section::Search && !selection.isEmpty() && !accountBusy)
                switchTo(Section::Search);
        });
        connect(&query, &QLineEdit::returnPressed, this, [this] { search(); });
        connect(&searchButton, &QPushButton::clicked, this, [this] { search(); });
        connect(&refresh, &QPushButton::clicked, this, [this] { reload(); });
        connect(&retry, &QPushButton::clicked, this, [this] {
            const auto action = retryAction;
            if (action) action();
        });
        connect(&more, &QPushButton::clicked, this, [this] { loadPage(page + 1); });
        connect(&accountButton, &QPushButton::clicked, this, [this] { account(false); });
        connect(&registerButton, &QPushButton::clicked, this, [this] { account(true); });
        connect(&banner, &QPushButton::clicked, this, [this] {
            if (!banners.isEmpty()) openLink(banners.at(bannerIndex).toObject().value("url").toString());
        });
        banner.selectSlide = [this](int index) {
            bannerIndex = index;
            updateBanner();
            rotation.start();
        };
        connect(&rotation, &QTimer::timeout, this, [this] {
            if (!banner.isVisible() || banner.underMouse() || preview->isVisible()) return;
            if (section == Section::Home && !banners.isEmpty()) {
                bannerIndex = (bannerIndex + 1) % banners.size();
                updateBanner();
            }
        });
        rotation.start(6500);

        QFile style(":/theme.qss");
        if (style.open(QIODevice::ReadOnly)) setStyleSheet(QString::fromUtf8(style.readAll()));
        switchTo(Section::Home);
    }

private:
    QStackedWidget *pages = nullptr;
    Ui::CategoryBox linkMode;
    QSettings settings{"WanAndroid", "Reader"};
    bool inside() const { return linkMode.currentIndex() == 1; }

    void updateLinkLabels()
    {
        const QString local = "应用内打开";
        const QString system = "系统浏览器打开";
        preview->openButton()->setText(inside() ? local : system);
        preview->alternateButton()->setText(inside() ? system : local);
    }

    void openLink(const QString &link, bool alternate = false)
    {
        if (link.trimmed().isEmpty()) return;
        const QUrl url = QUrl(QString::fromLatin1(BaseUrl)).resolved(QUrl(link.trimmed()));
        if (!url.isValid() || url.host().isEmpty() || !url.userInfo().isEmpty() ||
            (url.scheme() != "https" && url.scheme() != "http")) return;
#ifdef Q_OS_WIN
        if (inside() != alternate) {
            if (pages->currentIndex() != 0) return;
            singleClick.stop();
            auto *reader = createWebReader(url, [this] {
                auto *current = pages->currentWidget();
                if (pages->currentIndex() == 0) return;
                pages->setCurrentIndex(0);
                pages->removeWidget(current);
                current->deleteLater();
                if (preview->isVisible()) preview->setFocus();
                else rows.setFocus();
            });
            pages->addWidget(reader);
            pages->setCurrentWidget(reader);
            return;
        }
#else
        Q_UNUSED(alternate);
#endif
        QDesktopServices::openUrl(url);
    }

    WanApi api;
    Section section = Section::Home;
    QButtonGroup tabGroup;
    Ui::CategoryBox choices;
    QLineEdit query;
    Ui::FeedList rows;
    QWidget *topics = nullptr;
    Ui::Preview *preview = nullptr;
    QTimer singleClick;
    int actionRow = -1;
    bool pressedSave = false;
    QPersistentModelIndex previewIndex;
    QPushButton tiles;
    QLabel status;
    QPushButton searchButton{"搜索"}, accountButton{"登录"}, registerButton{"注册"};
    Ui::Spotlight banner;
    Ui::ArticleDelegate *delegate = nullptr;
    QLabel title, heading, empty, emptyArt;
    QPushButton refresh{"刷新"}, retry{"重试"}, more{"加载更多"}, density;
    QTimer rotation;
    QJsonArray banners, navigation;
    qsizetype bannerIndex = 0;
    QSet<QString> seen;
    std::function<void()> retryAction;
    quint64 generation = 0;
    int page = 0;
    bool complete = true, busy = false, signedIn = false, accountBusy = false;
    QString selection;

    void resizeEvent(QResizeEvent *event) override
    {
        QMainWindow::resizeEvent(event);
        if (topics) topics->setVisible(height() >= 730);
        if (preview) preview->setGeometry(centralWidget()->rect());
        banner.setFixedHeight(qBound(158, qMin((width()-254)/4, (height()-100)/3), 268));
        banner.setVisible(section == Section::Home && !banners.isEmpty() && height() >= 640);
    }

    void saveCurrent()
    {
        if (busy || accountBusy || !rows.currentItem()) return;
        if (signedIn) toggleFavorite();
        else account(false);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object != rows.viewport()) return QMainWindow::eventFilter(object, event);
        if (event->type() == QEvent::Leave) delegate->hover(-1);
        if (event->type() == QEvent::MouseButtonDblClick) singleClick.stop();
        if (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseButtonRelease && event->type() != QEvent::MouseButtonDblClick && event->type() != QEvent::MouseMove &&
            event->type() != QEvent::ToolTip) return false;
        const auto point = event->type() == QEvent::ToolTip
            ? static_cast<QHelpEvent *>(event)->pos()
            : static_cast<QMouseEvent *>(event)->pos();
        auto *item = rows.itemAt(point);
        const auto rect = item ? rows.visualItemRect(item) : QRect{};
        const auto article = item ? item->data(ArticleRole).toJsonObject() : QJsonObject{};
        const bool save = delegate->bookmark(rect).contains(point) && article.value("id").toInteger() > 0;
        const bool visit = delegate->external(rect).contains(point) && !article.value("link").toString().isEmpty();
        if (event->type() == QEvent::MouseButtonDblClick && (save || visit)) {
            actionRow = -1;
            return true;
        }
        if (event->type() == QEvent::MouseButtonPress) {
            actionRow = save || visit ? rows.row(item) : -1;
            pressedSave = save;
            if (actionRow >= 0) return true;
        }
        if (event->type() == QEvent::MouseMove) {
            delegate->hover(rows.row(item));
            rows.viewport()->setCursor(item ? Qt::PointingHandCursor : Qt::ArrowCursor);
        } else if (event->type() == QEvent::ToolTip && item) {
            auto tip = item->text();
            if (save) tip = !signedIn ? "登录后收藏" :
                (favoritesView() || article.value("collect").toBool() ? "取消收藏" : "收藏文章");
            if (visit) tip = inside() ? "应用内打开原文" : "在系统浏览器打开原文";
            QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(), tip.toHtmlEscaped(), &rows, rect);
            return true;
        } else if (event->type() == QEvent::MouseButtonRelease &&
                   static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton && actionRow >= 0) {
            const int start = std::exchange(actionRow, -1);
            if (start != rows.row(item) || !(save || visit) || save != pressedSave) return true;
            singleClick.stop();
            rows.setCurrentItem(item);
            if (save) saveCurrent();
            else openLink(article.value("link").toString());
            return true;
        }
        return false;
    }

    bool favoritesView() const { return section == Section::Mine && selection != "shares"; }

    void controls()
    {
        const bool hasItems = rows.count() > 0;
        rows.setVisible(hasItems);
        empty.setVisible(!hasItems);
        const bool guest = !hasItems && section == Section::Mine && !signedIn;
        emptyArt.setVisible(guest);
        empty.setAlignment(guest ? Qt::AlignHCenter | Qt::AlignTop : Qt::AlignCenter);
        empty.setMargin(guest ? 14 : 0);
        refresh.setVisible(!guest);
        empty.setText(status.text());
        status.setVisible(hasItems);
        refresh.setEnabled(!busy && !accountBusy);
        more.setVisible(!complete && !retryAction);
        more.setEnabled(!busy && !accountBusy);
        retry.setVisible(bool(retryAction));
        density.setVisible(hasItems);
        tiles.setVisible(hasItems);
        topics->setEnabled(!accountBusy);
        delegate->favorites = favoritesView();
        choices.setEnabled(!accountBusy);
        query.setEnabled(!accountBusy);
        searchButton.setEnabled(!accountBusy);
        accountButton.setEnabled(!busy && !accountBusy);
        registerButton.setEnabled(!busy && !accountBusy);
        for (auto *button : tabGroup.buttons()) button->setEnabled(!accountBusy);
    }

    void switchTo(Section next, const QString &term = {})
    {
        singleClick.stop();
        preview->hide();
        delegate->hover(-1);
        section = next;
        ++generation;
        selection = term;
        busy = false;
        complete = true;
        retryAction = {};
        seen.clear();
        rows.clear();
        tabGroup.button(static_cast<int>(next))->setChecked(true);
        const QSignalBlocker blocker(&choices);
        choices.clear();
        choices.setVisible(next != Section::Home && (next != Section::Mine || signedIn));
        banner.hide();
        const QStringList titles = {"首页", "知识体系", "开源项目", "网站导航", "搜索", "我的"};
        title.setText(titles.at(static_cast<int>(next)));
        heading.setText(next == Section::Home ? "最新文章" : "账号");
        heading.setVisible(next == Section::Home || (next == Section::Mine && !signedIn));
        if (next == Section::Search) {
            query.setFocus();
            if (!selection.isEmpty()) showSearchHeading();
        } else {
            query.clear();
        }
        accountButton.setVisible(next == Section::Mine);
        accountButton.setText(signedIn ? "退出登录" : "登录");
        registerButton.setVisible(next == Section::Mine && !signedIn);
        if (next == Section::Mine && signedIn) {
            choices.addItem("我的收藏", "favorites");
            choices.addItem("我的分享", "shares");
            selection = "favorites";
        }
        reload();
    }

    void fetch(const QString &path, QUrlQuery params, bool post, WanApi::Success handler,
               std::function<void()> retryRequest = {})
    {
        const auto ticket = ++generation;
        busy = true;
        retryAction = {};
        status.setText("正在加载…");
        controls();
        api.request(path, params, post, [this, ticket, handler](QJsonValue data) {
            if (ticket != generation) return;
            busy = false;
            status.clear();
            handler(data);
            controls();
        }, [this, ticket, retryRequest](const QString &error) {
            if (ticket != generation) return;
            busy = false;
            accountBusy = false;
            retryAction = retryRequest;
            status.setText(error);
            controls();
        });
    }

    void reload()
    {
        if (section == Section::Tree || section == Section::Projects || section == Section::Navigation) {
            directory();
        } else if (section == Section::Search && selection.isEmpty()) {
            fetch("hotkey/json", {}, false, [this](QJsonValue data) {
                const QSignalBlocker block(&choices);
                choices.clear();
                choices.addItem("热门搜索", QString{});
                for (const auto &entry : data.toArray()) {
                    const auto term = plain(entry.toObject().value("name").toString());
                    if (!term.isEmpty()) choices.addItem(term, term);
                }
                status.setText("输入关键词，或选择热门搜索。");
            }, [this] { reload(); });
        } else if (section == Section::Mine && !signedIn) {
            status.setText("登录玩 Android 账号后查看收藏和分享。");
            controls();
        } else {
            loadPage(0);
        }
    }

    void directory()
    {
        QString path = "tree/json";
        if (section == Section::Projects) path = "project/tree/json";
        if (section == Section::Navigation) path = "navi/json";
        fetch(path, {}, false, [this](QJsonValue data) {
            int index;
            {
                const QSignalBlocker block(&choices);
                choices.clear();
                if (section == Section::Projects) choices.addItem("最新项目", QString{});
                navigation = data.toArray();
                for (qsizetype i = 0; i < navigation.size(); ++i) {
                    const auto group = navigation.at(i).toObject();
                    const auto name = plain(group.value("name").toString());
                    if (section == Section::Tree) {
                        for (const auto &entry : group.value("children").toArray()) {
                            const auto child = entry.toObject();
                            choices.addItem(name + " / " + plain(child.value("name").toString()),
                                            QString::number(child.value("id").toInteger()));
                        }
                    } else {
                        choices.addItem(name, QString::number(section == Section::Navigation
                                              ? i : group.value("id").toInteger()));
                    }
                }
                index = choices.findData(selection);
                if (index < 0) index = 0;
                choices.setCurrentIndex(index);
            }
            if (choices.count()) choose(index);
            else status.setText("暂无分类");
        }, [this] { directory(); });
    }

    void choose(int index)
    {
        if (index < 0) return;
        const auto value = choices.itemData(index).toString();
        if (section == Section::Search) {
            if (!value.isEmpty()) {
                query.setText(value);
                search();
            }
            return;
        }
        selection = value;
        if (section == Section::Navigation) {
            rows.clear();
            seen.clear();
            ++generation;
            busy = false;
            retryAction = {};
            append(navigation.at(value.toInt()).toObject().value("articles").toArray());
            controls();
        } else {
            loadPage(0);
        }
    }

    void showSearchHeading()
    {
        choices.hide();
        heading.setText("搜索结果");
        heading.show();
    }

    void search()
    {
        const auto value = query.text().trimmed();
        if (value.isEmpty()) {
            query.setFocus();
            return;
        }
        if (section != Section::Search) {
            switchTo(Section::Search, value);
            return;
        }
        showSearchHeading();
        selection = value;
        loadPage(0);
    }

    void append(const QJsonArray &articles)
    {
        for (const auto &entry : articles) {
            const auto article = entry.toObject();
            const auto title = plain(article.value("title").toString());
            if (title.isEmpty()) continue;
            const auto id = article.value("id").toInteger();
            const auto key = id > 0 ? QString::number(id) : article.value("link").toString() + title;
            if (seen.contains(key)) continue;
            seen.insert(key);
            auto author = article.value("author").toString();
            if (author.isEmpty()) author = article.value("shareUser").toString();
            auto category = plain(article.value("chapterName").toString());
            const auto cover = Ui::cover(title);
            if (category == "自助" || category == "广场") {
                static const QHash<QString, QString> labels = {
                    {"compose", "Compose"}, {"ai", "AI"}, {"arch", "架构"},
                    {"android", "Android"}, {"kotlin", "Kotlin"}, {"flutter", "Flutter"}
                };
                category = labels.value(cover);
            }
            auto date = article.value("niceDate").toString();
            if (date.isEmpty()) date = article.value("niceShareDate").toString();
            if (date.size() >= 16 && date.at(4) == '-' && date.at(10) == ' ') date.truncate(10);
            QStringList meta;
            if (!author.isEmpty()) meta << plain(author);
            if (!date.isEmpty()) meta << plain(date);
            if (meta.isEmpty()) meta << QUrl(article.value("link").toString()).host();
            auto *item = new QListWidgetItem(title);
            item->setData(ArticleRole, article);
            item->setData(ArticleRole + 1, meta.join("   ·   "));
            item->setData(ArticleRole + 2, category);
            item->setData(ArticleRole + 3, cover);
            rows.addItem(item);
        }
        rows.arrange();
        status.setText(rows.count() ? QString("已加载 %1 条").arg(rows.count()) : QString("暂无内容"));
    }

    void loadPage(int number)
    {
        const bool first = number == 0;
        if (first) {
            rows.clear();
            seen.clear();
            complete = true;
        }
        const bool homeFirst = first && section == Section::Home;
        QString path = QString("article/list/%1/json").arg(number);
        QUrlQuery params;
        bool post = false;
        if (section == Section::Tree) params.addQueryItem("cid", selection);
        if (section == Section::Projects) {
            if (selection.isEmpty()) path = QString("article/listproject/%1/json").arg(number);
            else {
                path = QString("project/list/%1/json").arg(number + 1);
                params.addQueryItem("cid", selection);
            }
        }
        if (section == Section::Search) {
            post = true;
            path = QString("article/query/%1/json?page_size=20").arg(number);
            params.addQueryItem("k", selection);
        }
        if (section == Section::Mine) {
            path = favoritesView() ? QString("lg/collect/list/%1/json").arg(number)
                                   : QString("user/lg/private_articles/%1/json").arg(number);
        }
        if (!post) params.addQueryItem("page_size", "20");

        fetch(path, params, post, [this, number](QJsonValue data) {
            auto object = data.toObject();
            if (object.value("shareArticles").isObject()) object = object.value("shareArticles").toObject();
            if (!object.value("datas").isArray()) {
                status.setText("文章列表格式异常");
                retryAction = [this, number] { loadPage(number); };
                return;
            }
            page = number;
            complete = object.value("over").toBool(true);
            append(object.value("datas").toArray());
        }, [this, number] { loadPage(number); });

        if (homeFirst) {
            const auto ticket = generation;
            api.request("banner/json", {}, false, [this, ticket](QJsonValue data) {
                if (ticket != generation) return;
                banners = data.toArray();
                bannerIndex = 0;
                updateBanner();
            }, [](QString) {});
        }
    }

    void updateBanner()
    {
        banner.setVisible(!banners.isEmpty() && height() >= 640);
        if (!banners.isEmpty()) {
            banner.display(plain(banners.at(bannerIndex).toObject().value("title").toString()), bannerIndex, banners.size());
        }
    }

    void account(bool registration)
    {
        if (signedIn) {
            accountBusy = true;
            fetch("user/logout/json", {}, false, [this](QJsonValue) {
                api.clearSession();
                signedIn = false;
                accountBusy = false;
                switchTo(Section::Mine);
            });
            return;
        }

        QDialog dialog(this);
        dialog.setWindowTitle(registration ? "注册玩 Android" : "登录玩 Android");
        QFormLayout form(&dialog);
        QLineEdit username, password, repeat;
        password.setEchoMode(QLineEdit::Password);
        repeat.setEchoMode(QLineEdit::Password);
        form.addRow("用户名", &username);
        form.addRow("密码", &password);
        if (registration) form.addRow("确认密码", &repeat);
        QDialogButtonBox buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
        dialog.setMinimumWidth(380);
        form.setContentsMargins(24, 24, 24, 24);
        form.setSpacing(16);
        buttons.button(QDialogButtonBox::Ok)->setText(registration ? "注册" : "登录");
        buttons.button(QDialogButtonBox::Ok)->setObjectName("primary");
        buttons.button(QDialogButtonBox::Cancel)->setText("取消");
        form.addRow(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted) return;
        const auto user = username.text().trimmed();
        const auto secret = password.text();
        if (user.isEmpty() || secret.isEmpty() || (registration && secret != repeat.text())) {
            QMessageBox::information(this, "检查输入", "请输入用户名和密码，注册时两次密码需一致。");
            return;
        }
        QUrlQuery fields;
        fields.addQueryItem("username", user);
        fields.addQueryItem("password", secret);
        if (registration) fields.addQueryItem("repassword", repeat.text());
        accountBusy = true;
        fetch(registration ? "user/register" : "user/login", fields, true,
              [this, registration](QJsonValue) {
            accountBusy = false;
            signedIn = !registration;
            switchTo(Section::Mine);
            if (registration) status.setText("注册成功，请登录。");
        });
    }

    void toggleFavorite()
    {
        auto *item = rows.currentItem();
        auto article = item ? item->data(ArticleRole).toJsonObject() : QJsonObject{};
        const auto id = article.value("id").toInteger();
        if (!item || !signedIn || id <= 0) return;
        const QPersistentModelIndex savedIndex(rows.currentIndex());
        const bool remove = favoritesView();
        const bool collected = article.value("collect").toBool();
        QUrlQuery fields;
        QString action = collected ? "lg/uncollect_originId" : "lg/collect";
        if (remove) {
            action = "lg/uncollect";
            fields.addQueryItem("originId", QString::number(article.value("originId").toInteger(-1)));
        }
        fetch(QString("%1/%2/json").arg(action).arg(id), fields, true,
              [this, savedIndex, article, remove, collected](QJsonValue) mutable {
            if (!savedIndex.isValid()) return;
            auto *item = rows.item(savedIndex.row());
            if (remove) {
                seen.remove(QString::number(article.value("id").toInteger()));
                delete rows.takeItem(rows.row(item));
            } else {
                article.insert("collect", !collected);
                item->setData(ArticleRole, article);
            }
            status.setText("收藏状态已更新");
        });
    }
};
}

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    application.setApplicationName("WanAndroid");
    application.setStyle("Fusion");
    Window window;
    window.show();
    if (application.arguments().contains("--smoke-test")) {
        QTimer::singleShot(15000, &application, [&application, &window] {
            const auto *list = window.findChild<QListWidget *>("articleList");
            application.exit(list && list->count() > 0 ? 0 : 2);
        });
    }
    return application.exec();
}
