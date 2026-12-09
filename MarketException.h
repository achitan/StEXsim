#ifndef MARKET_EXCEPTION_H
#define MARKET_EXCEPTION_H

#include <exception>
#include <string>

// Thrown for simulator errors the program cannot continue from
class MarketException : public std::exception {
protected:
    std::string m_message;
public:
    explicit MarketException(const std::string& message) : m_message(message) {}
    virtual ~MarketException() noexcept {}

    virtual const char* what() const noexcept override {
        return m_message.c_str();
    }
};

#endif // MARKET_EXCEPTION_H