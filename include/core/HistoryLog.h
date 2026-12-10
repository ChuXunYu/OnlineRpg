#pragma once
#include <cstddef>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

/**
 * @brief 链表节点模板类
 * @tparam T 节点存储的数据类型
 *
 * 技术点: 模板 (Template)
 */
template <typename T>
struct Node {
    T data;
    Node<T>* next;

    explicit Node(const T& d) : data(d), next(nullptr) {}
    explicit Node(T&& d) : data(std::move(d)), next(nullptr) {}
};

/**
 * @brief 历史日志记录器 - 使用模板和手写链表实现 (完整 Rule of 5 + 异常安全)
 * @tparam T 日志条目的数据类型
 */
template <typename T>
class HistoryLog {
private:
    Node<T>* head;
    Node<T>* tail;
    size_t size;

public:
    HistoryLog() : head(nullptr), tail(nullptr), size(0) {}

    ~HistoryLog() {
        clear();
    }

    // 拷贝构造 (深拷贝)
    HistoryLog(const HistoryLog& other) : head(nullptr), tail(nullptr), size(0) {
        Node<T>* current = other.head;
        while (current != nullptr) {
            add(current->data);
            current = current->next;
        }
    }

    // 移动构造
    HistoryLog(HistoryLog&& other) noexcept
        : head(other.head), tail(other.tail), size(other.size) {
        other.head = nullptr;
        other.tail = nullptr;
        other.size = 0;
    }

    // 拷贝赋值 (copy-and-swap 保证强异常安全)
    HistoryLog& operator=(const HistoryLog& other) {
        if (this != &other) {
            HistoryLog temp(other);
            swap(temp);
        }
        return *this;
    }

    // 移动赋值
    HistoryLog& operator=(HistoryLog&& other) noexcept {
        if (this != &other) {
            clear();
            head = other.head;
            tail = other.tail;
            size = other.size;
            other.head = nullptr;
            other.tail = nullptr;
            other.size = 0;
        }
        return *this;
    }

    void swap(HistoryLog& other) noexcept {
        std::swap(head, other.head);
        std::swap(tail, other.tail);
        std::swap(size, other.size);
    }

    void add(const T& logEntry) {
        Node<T>* newNode = new Node<T>(logEntry);
        if (head == nullptr) {
            head = newNode;
            tail = newNode;
        } else {
            tail->next = newNode;
            tail = newNode;
        }
        size++;
    }

    void addFront(const T& logEntry) {
        Node<T>* newNode = new Node<T>(logEntry);
        if (head == nullptr) {
            head = newNode;
            tail = newNode;
        } else {
            newNode->next = head;
            head = newNode;
        }
        size++;
    }

    std::vector<T> getAllEntries() const {
        std::vector<T> entries;
        entries.reserve(size);

        Node<T>* current = head;
        while (current != nullptr) {
            entries.push_back(current->data);
            current = current->next;
        }

        return entries;
    }

    size_t getSize() const {
        return size;
    }

    bool isEmpty() const {
        return size == 0;
    }

    void clear() noexcept {
        Node<T>* current = head;
        while (current != nullptr) {
            Node<T>* temp = current;
            current = current->next;
            delete temp;
        }
        head = nullptr;
        tail = nullptr;
        size = 0;
    }

    const T& at(size_t index) const {
        if (index >= size) {
            throw std::out_of_range("Index out of range");
        }

        Node<T>* current = head;
        for (size_t i = 0; i < index; i++) {
            current = current->next;
        }

        return current->data;
    }

    void print(std::ostream& os = std::cout) const {
        Node<T>* current = head;
        size_t index = 0;
        while (current != nullptr) {
            os << "[" << index++ << "] " << current->data << "\n";
            current = current->next;
        }
    }
};
