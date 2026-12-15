#include "path_field.h"
#include "../core/files.h"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QPushButton>
#include <QStandardPaths>
#include <stdexcept>

using namespace std;
namespace fs = filesystem;

PathField::PathField(const QString& name, const QString& placeholder, const QString& filter, bool folder, QWidget* parent)
    : QWidget(parent), edit(new QLineEdit(this)), filter(filter), folder(folder) {
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    edit->setObjectName(name);
    edit->setPlaceholderText(placeholder);
    layout->addWidget(edit, 1);
    auto* button = new QPushButton(folder ? "Папка…" : "Выбрать…", this);
    layout->addWidget(button);

    connect(button, &QPushButton::clicked, this, &PathField::choose_path);
    setFocusProxy(edit);
}

void PathField::choose_path() {
    QString directory = text();
    if (directory.isEmpty())
        directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (directory.isEmpty())
        directory = QDir::currentPath();

    QString path;
    if (folder) {
        if (!QFileInfo(directory).isDir())
            directory = QFileInfo(directory).absolutePath();
        path = QFileDialog::getExistingDirectory(this, "Выбрать папку сохранения", directory);
    } else {
        path = QFileDialog::getOpenFileName(this, "Выбрать файл", directory, filter);
    }
    if (!path.isEmpty())
        setText(path);
}

QLineEdit* PathField::input() const {
    return edit;
}

QString PathField::text() const {
    return edit->text().trimmed();
}

void PathField::setText(const QString& text) {
    edit->setText(text);
    edit->setCursorPosition(0);
}

fs::path fs_path(const QString& path) {
    return fs::u8path(path.toStdString());
}

QString qt_path(const fs::path& path) {
    return QString::fromStdString(path.u8string());
}

QString carrier_suffix(const QString& path) {
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix != "bmp" && suffix != "png" && suffix != "wav")
        throw runtime_error("Выберите файл BMP, PNG или WAV");
    return suffix;
}

static void check_absolute(const QString& path) {
    if (path.isEmpty())
        throw runtime_error("Укажите путь к файлу");
    if (!QDir::isAbsolutePath(path))
        throw runtime_error("Укажите полный путь или выберите файл в диалоге");
}

fs::path input_path(const QString& path, const QString& suffix) {
    check_absolute(path);
    const QFileInfo file(path);
    if (!suffix.isEmpty() && file.suffix().compare(suffix, Qt::CaseInsensitive) != 0)
        throw runtime_error("Выберите файл ." + suffix.toStdString());
    const auto result = fs_path(path);
    if (!file_exists(result))
        throw runtime_error("Указанный файл не найден");
    return result;
}

fs::path output_path(const QString& path, const QString& suffix, const QString& default_name) {
    check_absolute(path);
    const QFileInfo typed(path);
    if (typed.isDir()) {
        QDir directory(path);
        QFileInfo default_file(default_name);
        QString name = directory.filePath(default_name);
        int number = 2;
        while (QFileInfo::exists(name) || QFileInfo(name).isSymLink()) {
            name = directory.filePath(default_file.completeBaseName() + "-" + QString::number(number) +
                                      "." + default_file.suffix());
            number++;
        }
        return fs_path(name);
    }
    if (path.endsWith('/'))
        throw runtime_error("Папка для сохранения не найдена");

    QString name = path;
    if (typed.suffix().isEmpty() && !suffix.isEmpty())
        name += "." + suffix;
    const QFileInfo file(name);
    if (!suffix.isEmpty() && file.suffix().compare(suffix, Qt::CaseInsensitive) != 0)
        throw runtime_error("Укажите имя результата с расширением ." + suffix.toStdString());
    if (!valid_file_name(file.fileName().toStdString()))
        throw runtime_error("Укажите допустимое имя файла результата");
    if (!file.absoluteDir().exists())
        throw runtime_error("Папка для сохранения не найдена");
    const auto result = fs_path(name);
    if (file_exists(result))
        throw runtime_error("Файл результата уже существует. Укажите другое имя");
    return result;
}
