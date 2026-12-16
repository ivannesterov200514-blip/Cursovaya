#include "core/auth.h"
#include "core/files.h"
#include "gui/login_dialog.h"
#include "gui/main_window.h"
#include "gui/path_field.h"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyleFactory>
#include <exception>
#include <stdexcept>

using namespace std;

static bool is_project_folder(const QDir& folder) {
    return QFileInfo(folder.filePath("CMakeLists.txt")).isFile() &&
           QFileInfo(folder.filePath("passwords/README.md")).isFile();
}

static QString account_folder() {
    const QDir current = QDir::current();
    if (is_project_folder(current))
        return current.filePath("passwords");

    QDir folder(QCoreApplication::applicationDirPath());
    do {
        if (is_project_folder(folder))
            return folder.filePath("passwords");
    } while (folder.cdUp());

    return {};
}

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setOrganizationName("NSTU");
    app.setApplicationName("SteganoCrypto");
    app.setStyle(QStyleFactory::create("Fusion"));

    QFile style(":/interface.qss");
    if (style.open(QIODevice::ReadOnly))
        app.setStyleSheet(QString::fromUtf8(style.readAll()));

    try {
        const QString local_passwords = account_folder();
        const QString data_root = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
        if (data_root.isEmpty())
            throw runtime_error("Не удалось открыть рабочую папку программы");
        const QString data_dir = QDir(data_root).filePath("NSTU/SteganoCrypto");
        if (!QDir().mkpath(data_dir) || !QDir::setCurrent(data_dir))
            throw runtime_error("Не удалось открыть рабочую папку программы");
        const WorkspaceLock lock;
        if (!QDir().mkpath("files"))
            throw runtime_error("Не удалось создать папку для файлов каталога");

        const QString password_path = local_passwords.isEmpty() ? QDir(data_dir).filePath("passwords") : local_passwords;
        prepare_account(fs_path(password_path));

        LoginDialog dialog(!account_exists());
        if (dialog.exec() != QDialog::Accepted)
            return 0;

        MainWindow window;
        window.show();
        return app.exec();
    } catch (const exception& error) {
        QMessageBox::critical(nullptr, "Ошибка запуска SteganoCrypto", QString::fromUtf8(error.what()));
        return 1;
    }
}