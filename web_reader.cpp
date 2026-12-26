#include "web_reader.h"
#include <QtWidgets>
#include <windows.h>
#include <WebView2.h>
#include <atomic>
#include <functional>
#include <utility>

namespace {
// All WebView2 callbacks run on the window's COM STA thread.
template<class Interface, class First, class Second>
class Callback final : public Interface {
public:
    using Fn = std::function<void(First, Second)>;
    Callback(REFIID id, Fn fn) : iid(id), call(std::move(fn)) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void **out) override
    {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (id != IID_IUnknown && id != iid) return E_NOINTERFACE;
        *out = static_cast<Interface *>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
    ULONG STDMETHODCALLTYPE Release() override
    {
        auto left = --refs;
        if (!left) delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE Invoke(First first, Second second) override
    {
        call(first, second);
        return S_OK;
    }
private:
    IID iid;
    Fn call;
    std::atomic<ULONG> refs{1};
};

template<class Interface, class First, class Second, class Fn, class Register>
HRESULT attach(REFIID id, Fn fn, Register registerCallback)
{
    auto *handler = new Callback<Interface, First, Second>(id, std::move(fn));
    const HRESULT result = registerCallback(handler);
    handler->Release();
    return result;
}

bool webAddress(const QUrl &url)
{
    return url.isValid() && !url.host().isEmpty() && url.userInfo().isEmpty()
        && (url.scheme() == "https" || url.scheme() == "http");
}

template<class Event>
QUrl eventUrl(Event *event)
{
    LPWSTR address = nullptr;
    event->get_Uri(&address);
    const auto url = QUrl(QString::fromWCharArray(address));
    CoTaskMemFree(address);
    return url;
}

class Reader final : public QWidget {
public:
    Reader(const QUrl &address, std::function<void()> exitReader)
        : current(address)
    {
        setObjectName("workspace");
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(12, 10, 12, 12);
        layout->setSpacing(8);
        auto *bar = new QHBoxLayout;
        auto *close = new QPushButton("返回应用");
        close->setObjectName("primary");
        auto *external = new QPushButton("系统浏览器打开");
        bar->addWidget(close);
        bar->addWidget(&back);
        bar->addWidget(&forward);
        bar->addWidget(&reload);
        location.setReadOnly(true);
        location.setMinimumWidth(120);
        location.setAccessibleName("当前网址");
        bar->addWidget(&location, 1);
        bar->addWidget(external);
        layout->addLayout(bar);
        notice.setTextFormat(Qt::PlainText);
        notice.setWordWrap(true);
        notice.setObjectName("status");
        layout->addWidget(&notice);
        layout->addWidget(&surface, 1);
        surface.setAttribute(Qt::WA_NativeWindow);
        showLocation();
        back.setEnabled(false);
        forward.setEnabled(false);
        reload.setEnabled(false);
        for (auto *button : {close, &back, &forward, &reload, external})
            button->setCursor(Qt::PointingHandCursor);
        connect(close, &QPushButton::clicked, this, [exitReader] { exitReader(); });
        connect(external, &QPushButton::clicked, this, [this] {
            if (webAddress(current)) QDesktopServices::openUrl(current);
        });
        connect(&back, &QPushButton::clicked, this, [this] { if (view) view->GoBack(); });
        connect(&forward, &QPushButton::clicked, this, [this] { if (view) view->GoForward(); });
        connect(&reload, &QPushButton::clicked, this, [this] {
            if (view) view->Reload();
        });
        surface.installEventFilter(this);
        QTimer::singleShot(0, this, [this] { initialize(); });
    }

    ~Reader() override
    {
        surface.removeEventFilter(this);
        if (controller) controller->Close();
        if (view) view->Release();
        if (controller) controller->Release();
        if (uninitialize) CoUninitialize();
    }

private:
    QUrl current;
    QLineEdit location;
    QLabel notice{"正在启动 WebView2…"};
    QPushButton back{"后退"}, forward{"前进"}, reload{"刷新"};
    QWidget surface;
    bool uninitialize = false;
    ICoreWebView2Controller *controller = nullptr;
    ICoreWebView2 *view = nullptr;

    void showLocation()
    {
        location.setText(current.toString(QUrl::FullyEncoded));
        location.setCursorPosition(0);
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == &surface && (event->type() == QEvent::Resize ||
                                    event->type() == QEvent::Show))
            fit();
        return false;
    }

    void fit()
    {
        if (!controller) return;
        RECT bounds{};
        GetClientRect(reinterpret_cast<HWND>(surface.winId()), &bounds);
        controller->put_Bounds(bounds);
    }

    void unavailable()
    {
        notice.setText("应用内浏览器启动失败。请检查 Microsoft Edge WebView2 Runtime，或点击右上角用系统浏览器打开。");
        notice.show();
    }

    void initialize()
    {
        const auto result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        if (FAILED(result)) return unavailable();
        uninitialize = true;
        static QLibrary loader(QCoreApplication::applicationDirPath() + "/WebView2Loader.dll");
        using Create = decltype(&CreateCoreWebView2EnvironmentWithOptions);
        auto create = reinterpret_cast<Create>(loader.resolve("CreateCoreWebView2EnvironmentWithOptions"));
        if (!create) return unavailable();
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + "/WebView2";
        if (!QDir().mkpath(folder)) return unavailable();
        const auto path = QDir::toNativeSeparators(folder).toStdWString();
        using Handler = ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler;
        auto hr = attach<Handler, HRESULT, ICoreWebView2Environment *>(
            IID_ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler,
            [self = QPointer<Reader>(this)](HRESULT result, ICoreWebView2Environment *env) {
                if (!self) return;
                if (FAILED(result) || !env) return self->unavailable();
                self->createController(env);
            }, [&](Handler *handler) { return create(nullptr, path.c_str(), nullptr, handler); });
        if (FAILED(hr)) unavailable();
    }

    void createController(ICoreWebView2Environment *env)
    {
        using Handler = ICoreWebView2CreateCoreWebView2ControllerCompletedHandler;
        auto hr = attach<Handler, HRESULT, ICoreWebView2Controller *>(
            IID_ICoreWebView2CreateCoreWebView2ControllerCompletedHandler,
            [self = QPointer<Reader>(this)](HRESULT result, ICoreWebView2Controller *host) {
                if (!self) {
                    if (host) host->Close();
                    return;
                }
                if (FAILED(result) || !host) return self->unavailable();
                self->controller = host;
                host->AddRef();
                if (FAILED(host->get_CoreWebView2(&self->view)) || !self->view)
                    return self->unavailable();
                self->start();
            }, [&](Handler *handler) {
                return env->CreateCoreWebView2Controller(reinterpret_cast<HWND>(surface.winId()), handler);
            });
        if (FAILED(hr)) unavailable();
    }

    void navigate(const QUrl &url)
    {
        if (!webAddress(url)) return;
        current = url;
        showLocation();
        if (FAILED(view->Navigate(url.toString(QUrl::FullyEncoded).toStdWString().c_str()))) {
            notice.setText("网页无法打开，请尝试系统浏览器。");
            notice.show();
        }
    }

    template<class Handler, class Args, class Fn>
    HRESULT listen(REFIID id,
                   HRESULT (STDMETHODCALLTYPE ICoreWebView2::*add)(Handler *, EventRegistrationToken *),
                   Fn fn)
    {
        EventRegistrationToken token{};
        return attach<Handler, ICoreWebView2 *, Args *>(
            id, [self = QPointer<Reader>(this), fn](ICoreWebView2 *, Args *args) {
                if (self) fn(*self, args);
            }, [&](Handler *handler) { return (view->*add)(handler, &token); });
    }

    void syncHistory()
    {
        BOOL canBack = FALSE, canForward = FALSE;
        view->get_CanGoBack(&canBack);
        view->get_CanGoForward(&canForward);
        back.setEnabled(canBack);
        forward.setEnabled(canForward);
        LPWSTR address = nullptr;
        view->get_Source(&address);
        const auto url = QUrl(QString::fromWCharArray(address));
        CoTaskMemFree(address);
        if (webAddress(url)) {
            current = url;
            showLocation();
        }
    }

    void start()
    {
        fit();
        controller->put_IsVisible(TRUE);
        using Starting = ICoreWebView2NavigationStartingEventArgs;
        using Popup = ICoreWebView2NewWindowRequestedEventArgs;
        using Completed = ICoreWebView2NavigationCompletedEventArgs;
        auto starting = listen<ICoreWebView2NavigationStartingEventHandler, Starting>(
            IID_ICoreWebView2NavigationStartingEventHandler, &ICoreWebView2::add_NavigationStarting,
            [](Reader &reader, Starting *args) {
                const auto url = eventUrl(args);
                if (!webAddress(url)) {
                    args->put_Cancel(TRUE);
                    return;
                }
                reader.notice.setText("正在加载网页…");
                reader.notice.show();
            });
        auto popup = listen<ICoreWebView2NewWindowRequestedEventHandler, Popup>(
            IID_ICoreWebView2NewWindowRequestedEventHandler, &ICoreWebView2::add_NewWindowRequested,
            [](Reader &reader, Popup *args) {
                args->put_Handled(TRUE);
                const auto url = eventUrl(args);
                BOOL initiated = FALSE;
                args->get_IsUserInitiated(&initiated);
                if (initiated && webAddress(url)) {
                    QTimer::singleShot(0, &reader, [&reader, url] { reader.navigate(url); });
                }
            });
        if (FAILED(starting) || FAILED(popup)) return unavailable();
        listen<ICoreWebView2HistoryChangedEventHandler, IUnknown>(
            IID_ICoreWebView2HistoryChangedEventHandler, &ICoreWebView2::add_HistoryChanged,
            [](Reader &reader, IUnknown *) { reader.syncHistory(); });
        auto completed = listen<ICoreWebView2NavigationCompletedEventHandler, Completed>(
            IID_ICoreWebView2NavigationCompletedEventHandler, &ICoreWebView2::add_NavigationCompleted,
            [](Reader &reader, Completed *args) {
                BOOL success = FALSE;
                args->get_IsSuccess(&success);
                reader.syncHistory();
                reader.notice.setText(success ? "" : "加载失败，可刷新重试或使用系统浏览器。");
                reader.notice.setVisible(!success);
            });
        if (FAILED(completed)) return unavailable();
        reload.setEnabled(true);
        navigate(current);
    }
};
}

QWidget *createWebReader(const QUrl &url, std::function<void()> onClose)
{
    return new Reader(url, std::move(onClose));
}
