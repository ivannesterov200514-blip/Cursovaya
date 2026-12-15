#pragma once
#include <QWidget>
#include <filesystem>

using namespace std;

class QLineEdit;

class PathField : public QWidget {
private:
    void choose_path();

    QLineEdit* edit;
    QString filter;
    bool folder;

public:
    PathField(const QString& name, const QString& placeholder, const QString& filter, bool folder, QWidget* parent = nullptr);

    QLineEdit* input() const;
    QString text() const;
    void setText(const QString& text);
};

filesystem::path fs_path(const QString& path);
QString qt_path(const filesystem::path& path);
QString carrier_suffix(const QString& path);
filesystem::path input_path(const QString& path, const QString& suffix);
filesystem::path output_path(const QString& path, const QString& suffix, const QString& default_name);
