#pragma once
#include "../core/records.h"
#include <QWidget>
#include <functional>

using namespace std;

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableWidget;

class CatalogPage : public QWidget {
private:
    void source_changed();
    void create_catalog();
    void select_by_image();
    void open_folder();
    void search_record();
    void filter_records();
    void clear_search();
    void add_item();
    void change_item();
    void remove_item();
    void open_selected();
    void refresh();
    void show_records(const vector<Record>& records);
    void set_status(const QString& message, bool error = false);
    void update_buttons();
    Record current_record() const;

    function<void(const Record&)> use_record;
    QComboBox* source;
    QLineEdit* search;
    QLineEdit* filter;
    QTableWidget* table;
    QLabel* status;
    QPushButton* find_button;
    QPushButton* edit_button;
    QPushButton* delete_button;
    QPushButton* use_button;

public:
    explicit CatalogPage(function<void(const Record&)> use_record, QWidget* parent = nullptr);
};