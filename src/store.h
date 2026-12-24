// Things the user has named and saved, one to a line in a text file: name|data. Any thread.
#pragma once
#include "menu.h"

class Book {
public:
    struct Entry { std::wstring name; std::string data; };
    explicit Book(const wchar_t* file) : file_(file) {}
    void load();                                                 // once, before the menu opens
    std::vector<Entry> all();
    std::wstring add(std::wstring name, const std::wstring& otherwise, const std::string& data);   // the name it got, always a new one; empty when it couldn't be written
    bool replace(const std::wstring& name, const std::string& data); bool rename(const std::wstring& from, std::wstring to); bool erase(const std::wstring& name);
private:
    bool write(std::vector<Entry> next); std::wstring free(std::wstring name) const;
    const wchar_t* file_; std::vector<Entry> list_; bool unread_ = false; struct Lock; void* lock_ = nullptr;   // an SRWLOCK
};
struct BookPage {
    Book* book; const wchar_t *save, *saveHint, *useHint, *replace, *none; wchar_t icon;
    std::function<void(std::wstring)> onSave; std::function<void(Book::Entry)> onUse; std::function<void(std::wstring)> onReplace;   // onUse and onReplace on the script thread
    std::function<std::wstring(const Book::Entry&)> value;
    std::function<std::wstring(const Book::Entry&)> picture = nullptr;   // the model whose picture to show
};
Items bookPage(const BookPage& p);
