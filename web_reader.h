#pragma once
#include <functional>
class QWidget;
class QUrl;
QWidget *createWebReader(const QUrl &url, std::function<void()> onClose);
