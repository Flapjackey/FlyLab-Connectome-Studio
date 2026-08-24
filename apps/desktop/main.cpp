#include <QApplication>
#include <QDir>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QtGlobal>
#include <memory>

#include "connection_dialog.hpp"
#include "desktop_logger.hpp"
#include "i18n/source_translator.hpp"
#include "main_window.hpp"

int main(int argc, char** argv) {
  QApplication application{argc, argv};
  application.setApplicationName("FlyLab Desktop");
  application.setOrganizationName("FlyLab");
  application.setApplicationVersion("0.1.0");

  QString language_override;
  for (int index = 1; index + 1 < argc; ++index)
    if (QString{argv[index]} == "--language") language_override = argv[index + 1];
  const auto language_code = flylab::desktop::normalized_language_code(
      language_override.isEmpty() ? QSettings{}.value("ui/language", "ru").toString()
                                  : language_override);
  application.setProperty("uiLanguage", language_code);
  flylab::desktop::SourceTranslator translator;
  QString language_error;
  if (translator.load_language(language_code, language_error))
    application.installTranslator(&translator);

  bool skip_connection = false;
  int initial_tab = 0;
  QString initial_device;
  QString screenshot_path;
  int screenshot_delay_ms = 500;
  for (int index = 1; index < argc; ++index) {
    const QString argument = argv[index];
    if (argument == "--skip-connect") skip_connection = true;
    if (argument == "--tab" && index + 1 < argc) initial_tab = QString{argv[++index]}.toInt();
    if (argument == "--device" && index + 1 < argc) initial_device = argv[++index];
    if (argument == "--screenshot" && index + 1 < argc) screenshot_path = argv[++index];
    if (argument == "--screenshot-delay" && index + 1 < argc)
      screenshot_delay_ms = QString{argv[++index]}.toInt();
  }

  flylab::desktop::LogSettings log_settings;
  const auto configured_log_root = qEnvironmentVariable("FLYLAB_DESKTOP_LOG_ROOT");
  if (configured_log_root.isEmpty()) {
    log_settings.root = QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)}
                            .filePath("logs")
                            .toStdString();
  } else {
    log_settings.root = configured_log_root.toStdString();
  }
  auto logger = std::make_shared<flylab::desktop::DesktopLogger>(log_settings);
  if (!language_error.isEmpty())
    logger->log(
        flylab::desktop::LogLevel::Warning, flylab::desktop::LogCategory::Application,
        "language_catalog_failed",
        {{"language", language_code.toStdString()}, {"message", language_error.toStdString()}});
  logger->log(flylab::desktop::LogLevel::Info, flylab::desktop::LogCategory::Application,
              "application_started");
  QString endpoint = qEnvironmentVariable("FLYLAB_ENDPOINT", "127.0.0.1:50051");
  if (!skip_connection) {
    flylab::desktop::ConnectionDialog dialog{logger};
    if (dialog.exec() != QDialog::Accepted) return 0;
    endpoint = dialog.endpoint();
  }

  if (!initial_device.isEmpty()) QSettings{}.setValue("execution/compute_device", initial_device);
  flylab::desktop::MainWindow window{logger, endpoint.toStdString()};
  window.select_tab(initial_tab);
  window.show();
  if (!screenshot_path.isEmpty()) {
    QTimer::singleShot(screenshot_delay_ms, &application, [&application, &window, screenshot_path] {
      const auto image = window.grab();
      image.save(screenshot_path);
      application.quit();
    });
  }
  return application.exec();
}
