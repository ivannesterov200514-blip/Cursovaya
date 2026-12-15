#pragma once
#include "../core/records.h"
#include <QMainWindow>
#include <cstdint>
#include <optional>

using namespace std;

struct ExtractedData;
struct StegoJob;
struct TaskResult;
struct CapacityResult;
template <typename T> class QFutureWatcher;
class QCloseEvent;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QRadioButton;
class QStackedWidget;
class QTabWidget;
class QTimer;
class PathField;

class MainWindow : public QMainWindow {
private:
    QWidget* make_hide_page();
    QWidget* make_extract_page();
    void closeEvent(QCloseEvent* event) override;
    void image_changed();
    void mode_changed(bool from_file);
    void update_preview();
    void capacity_ready();
    void update_capacity();
    void hide_message();
    void extract_message();
    void open_record(const Record& record);
    void start_operation(const StegoJob& job);
    void operation_ready();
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
    QTimer* preview_timer;
    QFutureWatcher<CapacityResult>* capacity_task;
    QFutureWatcher<TaskResult>* task;
    QString preview_path;
    QString carrier_details;
    optional<uint64_t> capacity;
    bool capacity_scanning = false;
    bool busy = false;

    PathField* stego_image;
    PathField* extract_output;
    QLineEdit* extract_password;
    QPlainTextEdit* extracted_text;
    QLabel* extract_status;

public:
    explicit MainWindow(QWidget* parent = nullptr);
};
