#include "connection_dialog.hpp"

#include <grpcpp/grpcpp.h>

#include <QApplication>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtGlobal>
#include <chrono>

#include "flylab.grpc.pb.h"

namespace flylab::desktop {

ConnectionDialog::ConnectionDialog(std::shared_ptr<DesktopLogger> logger, QWidget* parent)
    : QDialog(parent), logger_(std::move(logger)) {
  setWindowTitle(tr("Подключение к FlyLab"));
  setModal(true);
  resize(520, 230);

  auto* layout = new QVBoxLayout{this};
  auto* title = new QLabel{tr("Подключение к исследовательскому серверу"), this};
  title->setObjectName("connectionTitle");
  auto* form = new QFormLayout;
  endpoint_ = new QLineEdit{qEnvironmentVariable("FLYLAB_ENDPOINT", "127.0.0.1:50051"), this};
  endpoint_->setObjectName("endpointEdit");
  form->addRow(tr("Адрес сервера:"), endpoint_);
  status_ = new QLabel{tr("Готов к проверке совместимости"), this};
  status_->setObjectName("connectionStatus");
  connect_button_ = new QPushButton{tr("Подключиться"), this};
  connect_button_->setObjectName("connectButton");
  connect(connect_button_, &QPushButton::clicked, this, &ConnectionDialog::connect_to_server);
  layout->addWidget(title);
  layout->addLayout(form);
  layout->addWidget(status_);
  layout->addStretch();
  layout->addWidget(connect_button_);
}

QString ConnectionDialog::endpoint() const { return endpoint_->text().trimmed(); }

void ConnectionDialog::connect_to_server() {
  connect_button_->setEnabled(false);
  status_->setText(tr("Выполняется рукопожатие…"));
  QApplication::processEvents();

  const auto address = endpoint().toStdString();
  auto client = flylab::v1::ExperimentService::NewStub(
      grpc::CreateChannel(address, grpc::InsecureChannelCredentials()));
  grpc::ClientContext context;
  context.set_deadline(std::chrono::system_clock::now() + std::chrono::seconds{2});
  flylab::v1::HandshakeRequest request;
  request.set_api_version(1);
  request.set_client_name("flylab-desktop");
  request.set_client_version("0.1.0");
  flylab::v1::HandshakeResponse response;
  const auto result = client->Handshake(&context, request, &response);
  if (!result.ok()) {
    status_->setText(tr("Ошибка: %1").arg(QString::fromStdString(result.error_message())));
    logger_->log(LogLevel::Warning, LogCategory::Api, "handshake_failed",
                 {{"endpoint", address}, {"message", result.error_message()}});
    connect_button_->setEnabled(true);
    return;
  }

  logger_->log(LogLevel::Info, LogCategory::Api, "handshake_completed",
               {{"endpoint", address},
                {"api_version", response.api_version()},
                {"server_version", response.server_version()}});
  accept();
}

}  // namespace flylab::desktop
