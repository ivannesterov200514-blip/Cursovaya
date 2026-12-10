#include "main_window.h"
#include "catalog_page.h"
#include "path_field.h"
#include "../core/bmp.h"
#include "../core/files.h"
#include "../core/stego.h"
#include <QCloseEvent>
#include <QFutureWatcher>
#include <QImage>
#include <QImageReader>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QStackedWidget>
#include <QStringDecoder>
#include <QStyle>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrentRun>
#include <algorithm>
#include <exception>
#include <fstream>
#include <vector>

using namespace std;

namespace fs = filesystem;

static QLabel* label(const QString& title, const char* name, QWidget* parent) {
    auto* result = new QLabel(title, parent);
    result->setObjectName(name);
    result->setWordWrap(true);
    return result;
}

static QLineEdit* password_field(QWidget* parent, QVBoxLayout* form, const char* name, const QString& hint) {
    auto* entry = new QLineEdit(parent);
    entry->setObjectName(name);
    entry->setEchoMode(QLineEdit::Password);
    entry->setMaxLength(128);
    entry->setPlaceholderText(hint);
    entry->setAccessibleName("Пароль для скрываемых данных");
    form->addWidget(entry);
    return entry;
}

static void add_path(QVBoxLayout* layout, const QString& title, PathField* path) {
    auto* name = new QLabel(title, path->parentWidget());
    name->setObjectName("fieldLabel");
    name->setBuddy(path->input());
    layout->addWidget(name);
    layout->addWidget(path);
}

static QFrame* panel(QWidget* parent) {
    auto* result = new QFrame(parent);
    result->setObjectName("panel");
    return result;
}

static QVBoxLayout* panel_layout(QFrame* panel) {
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(19, 16, 19, 16);
    layout->setSpacing(8);
    return layout;
}

static void status_message(QLabel* status, const QString& message, bool error = false) {
    status->setProperty("error", error);
    status->style()->unpolish(status);
    status->style()->polish(status);
    status->setText(message);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("SteganoCrypto — скрытие данных в изображениях");
    resize(1080, 760);
    setMinimumSize(890, 690);

    auto* root = new QWidget(this);
    root->setObjectName("root");
    auto* main_layout = new QVBoxLayout(root);
    main_layout->setContentsMargins(0, 0, 0, 0);
    main_layout->setSpacing(0);
    setCentralWidget(root);

    auto* banner = new QFrame(root);
    banner->setObjectName("banner");
    auto* brand = new QVBoxLayout(banner);
    brand->setContentsMargins(28, 18, 28, 17);
    brand->setSpacing(2);
    brand->addWidget(label("SteganoCrypto", "brand", banner));
    brand->addWidget(label("Стеганография PVD в BMP и PNG", "brandCaption", banner));
    main_layout->addWidget(banner);

    tabs = new QTabWidget(root);
    tabs->setObjectName("workspaceTabs");
    tabs->setDocumentMode(true);
    tabs->addTab(make_hide_page(), "Скрытие");
    tabs->addTab(make_extract_page(), "Извлечение");
    tabs->addTab(new CatalogPage([this](const Record& record) { open_record(record); }, tabs), "Каталог");
    main_layout->addWidget(tabs, 1);
}

QWidget* MainWindow::make_hide_page() {
    auto* page = new QWidget(tabs);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(26, 17, 26, 22);
    layout->setSpacing(12);
    layout->addWidget(label("Скрыть сообщение", "pageTitle", page));

    auto* columns = new QHBoxLayout;
    columns->setSpacing(16);
    layout->addLayout(columns, 1);
    auto* fields = panel(page);
    auto* form = panel_layout(fields);
    columns->addWidget(fields, 3);
    auto* image = panel(page);
    auto* preview_layout = panel_layout(image);
    columns->addWidget(image, 2);

    cover = new PathField("coverPath", "Полный путь к BMP или PNG", "Изображения (*.bmp *.png)", false, fields);
    add_path(form, "Исходное изображение", cover);

    auto* modes = new QHBoxLayout;
    auto* manual_mode = new QRadioButton("Ввести текст", fields);
    manual_mode->setObjectName("manualMode");
    manual_mode->setChecked(true);
    file_mode = new QRadioButton("Загрузить любой файл", fields);
    file_mode->setObjectName("fileMode");
    modes->addWidget(manual_mode);
    modes->addWidget(file_mode);
    modes->addStretch();
    form->addSpacing(6);
    form->addLayout(modes);

    payload_pages = new QStackedWidget(fields);
    message = new QPlainTextEdit(payload_pages);
    message->setObjectName("manualText");
    message->setAccessibleName("Текст сообщения");
    message->setPlaceholderText("Введите текст, который нужно скрыть…");
    message->setMinimumHeight(91);
    message->setTabChangesFocus(true);
    payload_pages->addWidget(message);

    auto* file_page = new QWidget(payload_pages);
    auto* file_layout = new QVBoxLayout(file_page);
    file_layout->setContentsMargins(0, 0, 0, 0);
    text_file = new PathField("textPath", "Путь к файлу, например photo.jpg или audio.mp3", "Все файлы (*)", false, file_page);
    file_layout->addWidget(text_file);
    file_layout->addStretch();
    payload_pages->addWidget(file_page);
    form->addWidget(payload_pages, 1);

    hide_password = password_field(fields, form, "hideDataPassword", "Пароль для шифрования данных (необязательно)");
    hide_password->setToolTip("Пароль для данных задаётся отдельно. Шифрование занимает ещё 44 байта.");
    hide_output = new PathField("hideOutputPath", "Путь к новому изображению в исходном формате",
                                "Изображения (*.bmp *.png)", true, fields);
    form->addSpacing(6);
    add_path(form, "Куда сохранить изображение", hide_output);

    auto* hide_button = new QPushButton("Скрыть и сохранить", fields);
    hide_button->setObjectName("hideButton");
    hide_button->setProperty("primary", true);
    auto* submit = new QHBoxLayout;
    submit->addStretch();
    submit->addWidget(hide_button);
    form->addSpacing(5);
    form->addLayout(submit);

    preview_layout->addWidget(label("Исходное изображение", "cardTitle", image));
    preview = label("Выберите изображение для предпросмотра", "imagePreview", image);
    preview->setObjectName("imagePreview");
    preview->setAlignment(Qt::AlignCenter);
    preview->setMinimumSize(255, 170);
    preview_layout->addWidget(preview, 1);
    cover_size = label("Размер и вместимость появятся после выбора изображения.", "muted", image);
    preview_layout->addWidget(cover_size);
    byte_count = label("Размер сообщения: 0 байт.", "fieldLabel", image);
    byte_count->setObjectName("byteCount");
    preview_layout->addWidget(byte_count);

    hide_status = label("", "operationStatus", page);
    hide_status->setMinimumHeight(42);
    layout->addWidget(hide_status);

    auto* delay = new QTimer(page);
    delay->setSingleShot(true);
    delay->setInterval(250);
    connect(cover->input(), &QLineEdit::textChanged, this, [this, delay] {
        capacity.reset();
        cover_size->setText("Ожидание расчёта вместимости…");
        update_capacity();
        delay->start();
    });
    connect(delay, &QTimer::timeout, this, &MainWindow::update_preview);
    connect(message, &QPlainTextEdit::textChanged, this, &MainWindow::update_capacity);
    connect(text_file->input(), &QLineEdit::textChanged, this, &MainWindow::update_capacity);
    connect(hide_password, &QLineEdit::textChanged, this, &MainWindow::update_capacity);
    connect(file_mode, &QRadioButton::toggled, this, [this](bool enabled) {
        payload_pages->setCurrentIndex(enabled ? 1 : 0);
        update_capacity();
    });
    connect(hide_button, &QPushButton::clicked, this, &MainWindow::hide_message);
    return page;
}

QWidget* MainWindow::make_extract_page() {
    auto* page = new QWidget(tabs);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(26, 17, 26, 22);
    layout->setSpacing(12);
    layout->addWidget(label("Извлечь сообщение", "pageTitle", page));

    auto* columns = new QHBoxLayout;
    columns->setSpacing(16);
    layout->addLayout(columns, 1);
    auto* fields = panel(page);
    auto* form = panel_layout(fields);
    columns->addWidget(fields, 3);
    auto* preview_panel = panel(page);
    auto* preview_layout = panel_layout(preview_panel);
    columns->addWidget(preview_panel, 2);

    stego_image = new PathField("stegoImagePath", "Путь к BMP или PNG со скрытыми данными",
                                "Изображения (*.bmp *.png)", false, fields);
    add_path(form, "Изображение со скрытыми данными", stego_image);
    form->addSpacing(6);
    extract_output = new PathField("extractOutputPath", "Путь с расширением исходного файла", "Все файлы (*)", true, fields);
    add_path(form, "Куда сохранить извлечённые данные", extract_output);
    extract_password = password_field(fields, form, "extractDataPassword", "Пароль, если данные были зашифрованы");
    form->addStretch();

    auto* button = new QPushButton("Извлечь и сохранить", fields);
    button->setObjectName("extractButton");
    button->setProperty("primary", true);
    auto* submit = new QHBoxLayout;
    submit->addStretch();
    submit->addWidget(button);
    form->addLayout(submit);

    preview_layout->addWidget(label("Извлечённый текст", "cardTitle", preview_panel));
    extracted_text = new QPlainTextEdit(preview_panel);
    extracted_text->setObjectName("recoveredPreview");
    extracted_text->setReadOnly(true);
    extracted_text->setPlaceholderText("Здесь появится предпросмотр текста UTF-8.");
    preview_layout->addWidget(extracted_text, 1);

    extract_status = label("", "operationStatus", page);
    extract_status->setMinimumHeight(42);
    layout->addWidget(extract_status);
    connect(button, &QPushButton::clicked, this, &MainWindow::extract_message);
    return page;
}

static QImage make_thumbnail(ifstream& file, const Bmp& bmp) {
    QSize size(static_cast<int>(bmp.width), static_cast<int>(bmp.height));
    if (size.width() > 286 || size.height() > 218)
        size.scale(286, 218, Qt::KeepAspectRatio);
    size.setWidth(max(1, size.width()));
    size.setHeight(max(1, size.height()));
    QImage image(size, QImage::Format_RGB888);

    // Для предпросмотра читаем только строки, которые попадают в миниатюру.
    // Если даже одна строка слишком длинная, читаем только нужные пиксели.
    constexpr uint64_t ROW_LIMIT = 128 * 1024;
    vector<char> row(bmp.row_bytes <= ROW_LIMIT ? static_cast<size_t>(bmp.row_bytes) : 0);
    for (int y = 0; y < size.height(); y++) {
        const auto original_y = static_cast<uint64_t>(y) * bmp.height / size.height();
        const auto stored_y = bmp.top_down ? original_y : bmp.height - 1 - original_y;
        const auto offset = bmp.pixel_offset + stored_y * bmp.row_stride;
        if (!row.empty()) {
            file.seekg(static_cast<streamoff>(offset));
            if (!file.read(row.data(), static_cast<streamsize>(row.size())))
                return {};
        }
        auto* line = image.scanLine(y);
        for (int x = 0; x < size.width(); x++) {
            const auto column = static_cast<uint64_t>(x) * bmp.width / size.width() * 3;
            char sample[3];
            if (row.empty()) {
                file.seekg(static_cast<streamoff>(offset + column));
                if (!file.read(sample, sizeof(sample)))
                    return {};
            }
            const char* bgr = row.empty() ? sample : row.data() + column;
            line[x * 3] = static_cast<unsigned char>(bgr[2]);
            line[x * 3 + 1] = static_cast<unsigned char>(bgr[1]);
            line[x * 3 + 2] = static_cast<unsigned char>(bgr[0]);
        }
    }
    return image;
}

struct CapacityResult {
    optional<uint64_t> bytes;
    QString error;
};

static CapacityResult calculate_capacity(const fs::path& path) {
    try {
        return {image_capacity(path), {}};
    } catch (const exception& error) {
        return {nullopt, QString::fromUtf8(error.what())};
    }
}

void MainWindow::update_preview() {
    if (capacity_scanning)
        return;
    capacity.reset();
    preview->setText("Выберите изображение для предпросмотра");
    cover_size->setText("Размер и вместимость появятся после выбора изображения.");
    const QString selected = cover->text();
    if (!selected.isEmpty()) {
        try {
            const auto suffix = image_suffix(selected);
            const auto path = input_path(selected, suffix);
            QSize size;
            QImage thumbnail;
            if (suffix == "png") {
                QImageReader reader(qt_path(path), "png");
                size = reader.size();
                if (!size.isValid() || size.isEmpty())
                    throw runtime_error("Не удалось прочитать размеры PNG");
                const uint64_t pixels = static_cast<uint64_t>(size.width()) * size.height();
                // Крупные PNG декодируем только в фоновом потоке при обработке.
                if (pixels <= 4'000'000) {
                    QSize scaled = size;
                    scaled.scale(286, 218, Qt::KeepAspectRatio);
                    reader.setScaledSize(scaled.expandedTo(QSize(1, 1)));
                    thumbnail = reader.read();
                }
            } else {
                ifstream file(path, ios::binary);
                const Bmp bmp = read_bmp(file);
                size = QSize(static_cast<int>(bmp.width), static_cast<int>(bmp.height));
                thumbnail = make_thumbnail(file, bmp);
            }
            if (!thumbnail.isNull()) {
                preview->setPixmap(QPixmap::fromImage(thumbnail).scaled(286, 218, Qt::KeepAspectRatio, Qt::SmoothTransformation));
            } else {
                preview->setText("Предпросмотр недоступен");
            }
            const QString dimensions = QString("%1 × %2 px\n").arg(size.width()).arg(size.height());
            cover_size->setText(dimensions + "Расчёт вместимости PVD…");
            auto* watcher = new QFutureWatcher<CapacityResult>(this);
            capacity_scanning = true;
            connect(watcher, &QFutureWatcher<CapacityResult>::finished, this, [this, watcher, selected, dimensions] {
                const auto result = watcher->result();
                watcher->deleteLater();
                capacity_scanning = false;
                if (selected != cover->text()) {
                    update_preview();
                    return;
                }
                capacity = result.bytes;
                if (!result.error.isEmpty())
                    cover_size->setText(result.error);
                else if (capacity)
                    cover_size->setText(dimensions + QString("Вместимость PVD без шифрования: %1 байт").arg(*capacity));
                else
                    cover_size->setText(dimensions + "Заголовок сообщения не помещается");
                update_capacity();
            });
            watcher->setFuture(QtConcurrent::run(calculate_capacity, path));
        } catch (const exception& error) {
            cover_size->setText(QString::fromUtf8(error.what()));
        }
    }
    update_capacity();
}

void MainWindow::update_capacity() {
    qint64 size = 0;
    if (file_mode->isChecked()) {
        const QFileInfo file(text_file->text());
        size = file.isFile() ? file.size() : -1;
    } else {
        size = message->toPlainText().toUtf8().size();
    }
    if (size < 0) {
        status_message(byte_count, "Размер сообщения: —");
        return;
    }
    const auto overhead = hide_password->text().isEmpty() ? 0 : STEGO_ENCRYPTION_OVERHEAD;
    const bool too_big = capacity && static_cast<qulonglong>(size) + overhead > *capacity;
    status_message(byte_count, too_big
        ? QString("Размер сообщения: %1 байт. Превышена вместимость.").arg(size)
        : QString("Размер сообщения: %1 байт.").arg(size), too_big);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (busy)
        event->ignore();
    else
        QMainWindow::closeEvent(event);
}

enum class Operation { HideText, HideFile, Extract };

struct StegoJob {
    Operation operation;
    fs::path image;
    fs::path output;
    fs::path payload;
    string text;
    string password;
};

struct TaskResult {
    ExtractedData data{};
    QString error;
};

static TaskResult perform_operation(const StegoJob& job) {
    TaskResult result;
    try {
        if (job.operation == Operation::Extract) {
            constexpr size_t PREVIEW_LIMIT = 256 * 1024;
            result.data = extract_data(job.image, job.output, PREVIEW_LIMIT, job.password);
        } else if (job.operation == Operation::HideFile) {
            result.data.size = hide_data(job.image, job.payload, job.output, job.password);
        } else {
            result.data.size = hide_text(job.image, job.text, job.output, job.password);
        }
    } catch (const exception& error) {
        result.error = QString::fromUtf8(error.what());
    }
    return result;
}

void MainWindow::start_operation(const StegoJob& job) {
    const bool extracting = job.operation == Operation::Extract;
    QLabel* status = extracting ? extract_status : hide_status;
    const auto output = job.output;
    busy = true;
    tabs->setEnabled(false);
    status_message(status, extracting ? "Извлечение данных и запись файла…" : "Скрытие данных и запись изображения…");
    auto* watcher = new QFutureWatcher<TaskResult>(this);
    connect(watcher, &QFutureWatcher<TaskResult>::finished, this, [this, status, watcher, extracting, output] {
        const auto result = watcher->result();
        watcher->deleteLater();
        busy = false;
        tabs->setEnabled(true);
        if (!result.error.isEmpty())
            status_message(status, result.error, true);
        else if (extracting)
            show_extracted(output, result.data);
        else
            show_hidden(output, result.data);
    });
    watcher->setFuture(QtConcurrent::run(perform_operation, job));
}

void MainWindow::show_hidden(const fs::path& output, const ExtractedData& result) {
    const QString name = qt_path(output);
    hide_output->setText(name);
    stego_image->setText(name);
    status_message(hide_status, QString("Скрыто %1 байт. Изображение сохранено: %2").arg(result.size).arg(name));
}

void MainWindow::show_extracted(const fs::path& output, const ExtractedData& data) {
    const QString name = qt_path(output);
    extract_output->setText(name);
    QStringDecoder decoder(QStringDecoder::Utf8);
    const QString text = decoder(QByteArrayView(data.preview.data(), static_cast<qsizetype>(data.preview.size())));
    bool binary = false;
    for (QChar ch : text) {
        if (ch.unicode() < 32 && ch != '\n' && ch != '\r' && ch != '\t') {
            binary = true;
            break;
        }
    }
    if (decoder.hasError() || binary) {
        extracted_text->setPlaceholderText("Данные сохранены. Предпросмотр доступен для текста UTF-8.");
    } else if (data.size == 0) {
        extracted_text->setPlaceholderText("Скрытый файл пуст.");
    } else {
        extracted_text->setPlainText(text);
        if (data.size > data.preview.size())
            extracted_text->appendPlainText("… Предпросмотр сокращён.");
    }
    status_message(extract_status, QString("Извлечено %1 байт. Файл сохранён: %2").arg(data.size).arg(name));
}

void MainWindow::hide_message() {
    if (busy)
        return;
    try {
        const auto suffix = image_suffix(cover->text());
        const bool from_file = file_mode->isChecked();
        StegoJob job{};
        job.operation = from_file ? Operation::HideFile : Operation::HideText;
        job.image = input_path(cover->text(), suffix);
        job.output = output_path(hide_output->text(), suffix);
        if (from_file)
            job.payload = input_path(text_file->text(), "");
        else
            job.text = message->toPlainText().toStdString();
        job.password = hide_password->text().toStdString();
        start_operation(job);
    } catch (const exception& error) {
        status_message(hide_status, QString::fromUtf8(error.what()), true);
    }
}

void MainWindow::extract_message() {
    if (busy)
        return;
    extracted_text->clear();
    extracted_text->setPlaceholderText("Здесь появится предпросмотр текста UTF-8.");
    try {
        StegoJob job{};
        job.operation = Operation::Extract;
        job.image = input_path(stego_image->text(), image_suffix(stego_image->text()));
        const QString typed = extract_output->text();
        job.output = output_path(typed, QFileInfo(typed).suffix().isEmpty() ? "txt" : "");
        job.password = extract_password->text().toStdString();
        start_operation(job);
    } catch (const exception& error) {
        status_message(extract_status, QString::fromUtf8(error.what()), true);
    }
}

void MainWindow::open_record(const Record& record) {
    const auto image = fs::absolute(user_file(record.image, false));
    const auto data = fs::absolute(user_file(record.payload, false));
    cover->setText(qt_path(image));
    text_file->setText(qt_path(data));
    file_mode->setChecked(true);
    hide_output->setText("");
    status_message(hide_status, "");
    tabs->setCurrentIndex(0);
}
