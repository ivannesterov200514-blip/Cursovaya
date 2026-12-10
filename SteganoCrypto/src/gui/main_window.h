#pragma once
#include "../core/records.h"
#include <QMainWindow>
#include <cstdint>
#include <optional>

using namespace std;

struct ExtractedData;
struct StegoJob;
class QCloseEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QRadioButton;
class QStackedWidget;
class QTabWidget;
class PathField;

class MainWindow : public QMainWindow {
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    QWidget* make_hide_page();
    QWidget* make_extract_page();
    void closeEvent(QCloseEvent* event) override;
    void update_preview();
    void update_capacity();
    void hide_message();
    void extract_message();
    void open_record(const Record& record);
    void start_operation(const StegoJob& job);
    void show_hidden(const filesystem::path& output, const ExtractedData& result);
    void show_extracted(const filesystem::path& output, const ExtractedData& result);

    QTabWidget* tabs;
    PathField* cover;
    PathField* text_file;
    PathField* hide_output;
    QRadioButton* file_mode;
    QStackedWidget* payload_pages;
    QPlainTextEdit* message;
    QLineEdit* hide_password;
    QLabel* preview;
    QLabel* cover_size;
    QLabel* byte_count;
    QLabel* hide_status;
    optional<uint64_t> capacity;
    bool capacity_scanning = false;
    bool busy = false;

    PathField* stego_image;
    PathField* extract_output;
    QLineEdit* extract_password;
    QPlainTextEdit* extracted_text;
    QLabel* extract_status;
};
