#pragma once

#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace calculator
{
inline std::string_view OperatorLabel(char command)
{
    switch (command)
    {
    case '+': return "+";
    case '-': return "−";
    case '*': return "×";
    case '/': return "÷";
    default: return {};
    }
}

struct Result
{
    std::string expression;
    double value;
};

class Calculator
{
  public:
    std::optional<Result> Press(char command)
    {
        switch (command)
        {
        case 'C': Restore(0); break;

        case '\b':

            if (!entry_.empty()) entry_.pop_back();

            if (entry_ == "-") entry_.clear();

            break;

        case '~':

            if (entry_.starts_with('-')) entry_.erase(0, 1);

            else if (!entry_.empty()) entry_.insert(0, 1, '-');

            else if (pending_ || total_ == 0) entry_ = "-0";

            else total_ = -total_;

            break;

        case '+':
        case '-':
        case '*':
        case '/':
        case '=': return Evaluate(command);

        default:

            if (HasError()) Restore(0);

            if (entry_.empty()) entry_ = "0";

            if (command != '.' && entry_ == "0") entry_.front() = command;
            else if (command != '.' && entry_ == "-0") entry_.back() = command;
            else if (entry_.size() < 12 && (command != '.' || entry_.find('.') == std::string::npos)) entry_ += command;

            break;
        }

        return std::nullopt;
    }

    void Restore(double value)
    {
        entry_.clear();
        total_ = value;
        pending_ = '\0';
    }

    std::string Display() const
    {
        if (!entry_.empty()) return entry_;

        return Format(total_);
    }

    std::string Expression() const
    {
        if (!pending_) return {};

        std::string expression = Format(total_);
        expression += ' ';
        expression += OperatorLabel(pending_);
        return expression;
    }

    bool IsPending(char command) const
    {
        return command == pending_;
    }

    bool HasError() const
    {
        return !std::isfinite(total_);
    }

    static std::string Format(double value)
    {
        if (!std::isfinite(value)) return "Error";

        if (value == 0) value = 0.0;

        char text[32];
        std::snprintf(text, sizeof text, "%.12g", value);
        return text;
    }

  private:
    std::optional<Result> Evaluate(char command)
    {
        std::string expression;

        if (!entry_.empty())
        {
            if (command == '=')
            {
                expression = Expression();

                if (!expression.empty()) expression += ' ';

                expression += entry_;
            }

            const double operand = std::stod(entry_);

            if (pending_ == '+') total_ += operand;
            else if (pending_ == '-') total_ -= operand;
            else if (pending_ == '*') total_ *= operand;
            else if (pending_ == '/') total_ /= operand;
            else total_ = operand;

            entry_.clear();
        }

        pending_ = '\0';

        if (HasError()) return std::nullopt;

        if (command != '=') pending_ = command;

        if (expression.empty()) return std::nullopt;

        return Result{expression + " =", total_};
    }

    std::string entry_;
    double total_ = 0;
    char pending_ = '\0';
};
}
