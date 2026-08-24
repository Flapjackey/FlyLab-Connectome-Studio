#pragma once

#include <QDialog>
#include <memory>

#include "desktop_logger.hpp"

class QLabel;
class QLineEdit;
class QPushButton;

namespace flylab::desktop {

class ConnectionDialog final : public QDialog {
  Q_OBJECT

 public:
  explicit ConnectionDialog(std::shared_ptr<DesktopLogger> logger, QWidget* parent = nullptr);
  [[nodiscard]] QString endpoint() const;

 private slots:
  void connect_to_server();

 private:
  std::shared_ptr<DesktopLogger> logger_;
  QLineEdit* endpoint_{};
  QLabel* status_{};
  QPushButton* connect_button_{};
};

}  // namespace flylab::desktop
