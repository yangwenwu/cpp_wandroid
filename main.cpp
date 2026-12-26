#include <QtWidgets>
#include <QtNetwork>
#include <functional>
#include <utility>

namespace {
constexpr auto BaseUrl = "https://wanandroid.com/";
constexpr int ArticleRole = Qt::UserRole;

QString plain(QString source)
{
    static const QRegularExpression tags(QStringLiteral("<[^>]*>"));
    source.remove(tags);
    return QTextDocumentFragment::fromHtml(source.replace('<', "&lt;")).toPlainText().trimmed();
}

void openLink(const QString &link)
{
    const QUrl url = QUrl(QString::fromLatin1(BaseUrl)).resolved(QUrl(link));
    if (!link.isEmpty() && !url.host().isEmpty() &&
        (url.scheme() == "https" || url.scheme() == "http")) {
        QDesktopServices::openUrl(url);
    }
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
        setWindowTitle(QStringLiteral("玩 Android · C++ 桌面客户端"));
        resize(1080, 740);
        setMinimumSize(760, 500);
        auto *body = new QWidget;
        setCentralWidget(body);
        auto *column = new QVBoxLayout(body);
        column->setContentsMargins(26, 22, 26, 22);
        column->setSpacing(12);
        auto *title = new QLabel(QStringLiteral("玩 Android"));
        title->setObjectName("brand");
        column->addWidget(title);

        auto *tabs = new QHBoxLayout;
        tabGroup.setExclusive(true);
        const QStringList labels = {"首页", "知识体系", "项目", "导航", "搜索", "我的"};
        for (int i = 0; i < labels.size(); ++i) {
            auto *button = new QPushButton(labels[i]);
            button->setCheckable(true);
            tabGroup.addButton(button, i);
            tabs->addWidget(button);
        }
        connect(&tabGroup, &QButtonGroup::idClicked, this,
                [this](int index) { switchTo(static_cast<Section>(index)); });
        column->addLayout(tabs);

        auto *toolbar = new QHBoxLayout;
        toolbar->addWidget(&choices, 1);
        query.setPlaceholderText("文章、项目或技术关键词");
        toolbar->addWidget(&query, 1);
        toolbar->addWidget(&searchButton);
        toolbar->addWidget(&accountButton);
        toolbar->addWidget(&registerButton);
        column->addLayout(toolbar);
        column->addWidget(&banner);
        rows.setObjectName("articleList");
        rows.setAlternatingRowColors(true);
        column->addWidget(&rows, 1);
        status.setTextFormat(Qt::PlainText);
        status.setWordWrap(true);
        column->addWidget(&status);

        auto *footer = new QHBoxLayout;
        for (auto *button : {&refresh, &retry, &more, &open, &favorite}) footer->addWidget(button);
        column->addLayout(footer);
        connect(&choices, &QComboBox::currentIndexChanged, this, [this](int index) { choose(index); });
        connect(&query, &QLineEdit::returnPressed, this, [this] { search(); });
        connect(&searchButton, &QPushButton::clicked, this, [this] { search(); });
        connect(&refresh, &QPushButton::clicked, this, [this] { reload(); });
        connect(&retry, &QPushButton::clicked, this, [this] {
            const auto action = retryAction;
            if (action) action();
        });
        connect(&more, &QPushButton::clicked, this, [this] { loadPage(page + 1); });
        connect(&open, &QPushButton::clicked, this, [this] { openLink(selected().value("link").toString()); });
        connect(&rows, &QListWidget::itemActivated, this, [](QListWidgetItem *item) {
            openLink(item->data(ArticleRole).toJsonObject().value("link").toString());
        });
        connect(&rows, &QListWidget::currentItemChanged, this, [this] { controls(); });
        connect(&favorite, &QPushButton::clicked, this, [this] { toggleFavorite(); });
        connect(&accountButton, &QPushButton::clicked, this, [this] { account(false); });
        connect(&registerButton, &QPushButton::clicked, this, [this] { account(true); });
        connect(&banner, &QPushButton::clicked, this, [this] {
            if (!banners.isEmpty()) openLink(banners.at(bannerIndex).toObject().value("url").toString());
        });
        connect(&rotation, &QTimer::timeout, this, [this] {
            if (section == Section::Home && !banners.isEmpty()) {
                bannerIndex = (bannerIndex + 1) % banners.size();
                updateBanner();
            }
        });
        rotation.start(6500);

        setStyleSheet(R"(
            QMainWindow { background: #101827; }
            QWidget { color: #e6effa; font-size: 14px; }
            QLabel#brand { font-size: 29px; font-weight: bold; color: #8cf1bf; }
            QPushButton, QComboBox, QLineEdit { background: #202c42; border: 1px solid #394a65;
                border-radius: 8px; padding: 9px 12px; }
            QPushButton:checked, QPushButton:hover { background: #28584d; }
            QPushButton:disabled { color: #8390a4; }
            QListWidget { background: #172235; alternate-background-color: #1b2840;
                border: 1px solid #354561; border-radius: 10px; }
            QListWidget::item { padding: 10px; }
            QListWidget::item:selected { background: #28584d; }
            QComboBox QAbstractItemView, QDialog { background: #202c42; }
        )");
        switchTo(Section::Home);
    }

private:
    WanApi api;
    Section section = Section::Home;
    QButtonGroup tabGroup;
    QComboBox choices;
    QLineEdit query;
    QListWidget rows;
    QLabel status;
    QPushButton searchButton{"搜索"}, accountButton{"登录"}, registerButton{"注册"};
    QPushButton banner, refresh{"刷新"}, retry{"重试"}, more{"加载更多"};
    QPushButton open{"打开原文"}, favorite{"收藏"};
    QTimer rotation;
    QJsonArray banners, navigation;
    qsizetype bannerIndex = 0;
    QSet<QString> seen;
    std::function<void()> retryAction;
    quint64 generation = 0;
    int page = 0;
    bool complete = true, busy = false, signedIn = false, accountBusy = false;
    QString selection;

    QJsonObject selected() const
    {
        const auto *item = rows.currentItem();
        return item ? item->data(ArticleRole).toJsonObject() : QJsonObject{};
    }

    bool favoritesView() const { return section == Section::Mine && selection != "shares"; }

    void controls()
    {
        const auto article = selected();
        const bool valid = article.value("id").toInteger() > 0;
        refresh.setEnabled(!busy && !accountBusy);
        more.setEnabled(!busy && !complete);
        retry.setVisible(bool(retryAction));
        open.setEnabled(!article.value("link").toString().isEmpty());
        favorite.setEnabled(!busy && !accountBusy && signedIn && valid);
        favorite.setText(favoritesView() || article.value("collect").toBool() ? "取消收藏" : "收藏");
        accountButton.setEnabled(!busy && !accountBusy);
        registerButton.setEnabled(!busy && !accountBusy);
        for (auto *button : tabGroup.buttons()) button->setEnabled(!accountBusy);
    }

    void switchTo(Section next)
    {
        section = next;
        ++generation;
        selection.clear();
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
        query.setVisible(next == Section::Search);
        searchButton.setVisible(next == Section::Search);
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
            append(navigation.at(value.toInt()).toObject().value("articles").toArray());
        } else {
            loadPage(0);
        }
    }

    void search()
    {
        const auto value = query.text().trimmed();
        if (section != Section::Search || value.isEmpty()) return;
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
            QStringList meta;
            for (const auto &part : {author, article.value("chapterName").toString(),
                                     article.value("niceDate").toString()}) {
                if (!part.isEmpty()) meta << plain(part);
            }
            auto *item = new QListWidgetItem(title + (meta.isEmpty() ? QString{} : "\n" + meta.join(" · ")));
            item->setData(ArticleRole, article);
            rows.addItem(item);
        }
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
        banner.setVisible(!banners.isEmpty());
        if (!banners.isEmpty()) {
            banner.setText("推荐 · " + plain(banners.at(bannerIndex).toObject().value("title").toString()));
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
        form.addRow(&buttons);
        connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        if (dialog.exec() != QDialog::Accepted) return;
        const auto user = username.text().trimmed();
        const auto secret = password.text();
        if (user.isEmpty() || secret.isEmpty() || (registration && secret != repeat.text())) {
            status.setText("请输入用户名和密码，注册时两次密码需一致。");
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
        auto article = selected();
        const auto id = article.value("id").toInteger();
        if (!item || !signedIn || id <= 0) return;
        const bool remove = favoritesView();
        const bool collected = article.value("collect").toBool();
        QUrlQuery fields;
        QString action = collected ? "lg/uncollect_originId" : "lg/collect";
        if (remove) {
            action = "lg/uncollect";
            fields.addQueryItem("originId", QString::number(article.value("originId").toInteger(-1)));
        }
        fetch(QString("%1/%2/json").arg(action).arg(id), fields, true,
              [this, item, article, remove, collected](QJsonValue) mutable {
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


