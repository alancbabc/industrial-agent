#include "tools/math_safe.h"
#include <cmath>
#include <stack>
#include <sstream>
#include <stdexcept>
#include <locale>
#include <codecvt>
#include <algorithm>

namespace industrial_agent {

namespace {

enum class OpType { ADD, SUB, MUL, DIV, POW, MOD, FLOORDIV, UADD, USUB };

struct OpInfo {
    int precedence;
    bool right_assoc;
};

static const std::map<OpType, OpInfo> PRECEDENCE = {
    {OpType::ADD, {1, false}},
    {OpType::SUB, {1, false}},
    {OpType::MUL, {2, false}},
    {OpType::DIV, {2, false}},
    {OpType::MOD, {2, false}},
    {OpType::FLOORDIV, {2, false}},
    {OpType::POW, {3, true}},
};

static bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

static bool is_whitespace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

class Tokenizer {
public:
    Tokenizer(const String& expr) : expr_(expr), pos_(0) {}

    struct Token {
        enum Type { NUMBER, PLUS, MINUS, MUL, DIV, POW, MOD, LPAREN, RPAREN, END } type;
        String value;
    };

    std::vector<Token> tokenize() {
        std::vector<Token> tokens;
        while (pos_ < expr_.size()) {
            skip_whitespace();
            if (pos_ >= expr_.size()) break;

            char c = expr_[pos_];
            if (is_digit(c) || c == '.') {
                tokens.push_back(read_number());
            } else if (c == '+') {
                pos_++;
                tokens.push_back({Token::PLUS, "+"});
            } else if (c == '-') {
                pos_++;
                tokens.push_back({Token::MINUS, "-"});
            } else if (c == '*') {
                pos_++;
                tokens.push_back({Token::MUL, "*"});
            } else if (c == '/') {
                pos_++;
                tokens.push_back({Token::DIV, "/"});
            } else if (c == '^') {
                pos_++;
                tokens.push_back({Token::POW, "^"});
            } else if (c == '%') {
                pos_++;
                tokens.push_back({Token::MOD, "%"});
            } else if (c == '(') {
                pos_++;
                tokens.push_back({Token::LPAREN, "("});
            } else if (c == ')') {
                pos_++;
                tokens.push_back({Token::RPAREN, ")"});
            } else {
                throw std::runtime_error("Unsupported character: " + String(1, c));
            }
        }
        tokens.push_back({Token::END, ""});
        return tokens;
    }

private:
    String expr_;
    size_t pos_;

    void skip_whitespace() {
        while (pos_ < expr_.size() && is_whitespace(expr_[pos_])) {
            pos_++;
        }
    }

    Token read_number() {
        String num;
        bool has_dot = false;
        while (pos_ < expr_.size()) {
            char c = expr_[pos_];
            if (is_digit(c)) {
                num += c;
                pos_++;
            } else if (c == '.' && !has_dot) {
                has_dot = true;
                num += c;
                pos_++;
            } else {
                break;
            }
        }
        return {Token::NUMBER, num};
    }
};

class Parser {
public:
    Parser(const std::vector<Tokenizer::Token>& tokens) : tokens_(tokens), pos_(0) {}

    Variant<Int, Double> parse() {
        Variant<Int, Double> result = parse_expression(0);
        if (tokens_[pos_].type != Tokenizer::Token::END) {
            throw std::runtime_error("Unexpected content after expression");
        }
        return result;
    }

private:
    std::vector<Tokenizer::Token> tokens_;
    size_t pos_;

    const Tokenizer::Token& current() const { return tokens_[pos_]; }

    void advance() { pos_++; }

    Variant<Int, Double> parse_expression(int min_prec) {
        Variant<Int, Double> left = parse_primary();

        while (current().type != Tokenizer::Token::END &&
               current().type != Tokenizer::Token::RPAREN) {
            OpType op;
            switch (current().type) {
                case Tokenizer::Token::PLUS: op = OpType::ADD; break;
                case Tokenizer::Token::MINUS: op = OpType::SUB; break;
                case Tokenizer::Token::MUL: op = OpType::MUL; break;
                case Tokenizer::Token::DIV: op = OpType::DIV; break;
                case Tokenizer::Token::MOD: op = OpType::MOD; break;
                case Tokenizer::Token::POW: op = OpType::POW; break;
                default: return left;
            }

            auto it = PRECEDENCE.find(op);
            if (it == PRECEDENCE.end()) return left;

            int prec = it->second.precedence;
            if (prec < min_prec) return left;

            bool right_assoc = it->second.right_assoc;
            advance();

            Variant<Int, Double> right = parse_expression(right_assoc ? prec : prec + 1);

            left = apply_op(op, left, right);
        }

        return left;
    }

    Variant<Int, Double> parse_primary() {
        const auto& tok = current();

        if (tok.type == Tokenizer::Token::MINUS) {
            advance();
            Variant<Int, Double> val = parse_primary();
            return negate(val);
        }

        if (tok.type == Tokenizer::Token::PLUS) {
            advance();
            return parse_primary();
        }

        if (tok.type == Tokenizer::Token::LPAREN) {
            advance();
            auto val = parse_expression(0);
            if (current().type != Tokenizer::Token::RPAREN) {
                throw std::runtime_error("Missing closing parenthesis");
            }
            advance();
            return val;
        }

        if (tok.type == Tokenizer::Token::NUMBER) {
            advance();
            String num_str = tok.value;
            if (num_str.find('.') != String::npos) {
                return std::stod(num_str);
            } else {
                return std::stoi(num_str);
            }
        }

        throw std::runtime_error("Expected number or expression, got: " + tok.value);
    }

    static Variant<Int, Double> negate(Variant<Int, Double> v) {
        if (std::holds_alternative<Int>(v)) {
            return -std::get<Int>(v);
        } else {
            return -std::get<Double>(v);
        }
    }

    static Variant<Int, Double> apply_op(OpType op, Variant<Int, Double> a, Variant<Int, Double> b) {
        bool a_is_int = std::holds_alternative<Int>(a);
        bool b_is_int = std::holds_alternative<Int>(b);

        if (a_is_int && b_is_int) {
            Int ia = std::get<Int>(a);
            Int ib = std::get<Int>(b);
            switch (op) {
                case OpType::ADD: return ia + ib;
                case OpType::SUB: return ia - ib;
                case OpType::MUL: return ia * ib;
                case OpType::DIV:
                    if (ib == 0) throw std::runtime_error("Division by zero");
                    return ia / ib;
                case OpType::MOD:
                    if (ib == 0) throw std::runtime_error("Modulo by zero");
                    return ia % ib;
                case OpType::FLOORDIV:
                    if (ib == 0) throw std::runtime_error("Floor division by zero");
                    return ia / ib;
                case OpType::POW: {
                    if (ib < 0) return std::pow(static_cast<Double>(ia), static_cast<Double>(ib));
                    Int result = 1;
                    while (ib > 0) {
                        if (ib & 1) result *= ia;
                        ia *= ia;
                        ib >>= 1;
                    }
                    return result;
                }
                default: throw std::runtime_error("Unknown operator");
            }
        } else {
            Double da = a_is_int ? static_cast<Double>(std::get<Int>(a)) : std::get<Double>(a);
            Double db = b_is_int ? static_cast<Double>(std::get<Int>(b)) : std::get<Double>(b);
            switch (op) {
                case OpType::ADD: return da + db;
                case OpType::SUB: return da - db;
                case OpType::MUL: return da * db;
                case OpType::DIV:
                    if (db == 0.0) throw std::runtime_error("Division by zero");
                    return da / db;
                case OpType::MOD:
                    if (db == 0.0) throw std::runtime_error("Modulo by zero");
                    return std::fmod(da, db);
                case OpType::FLOORDIV:
                    if (db == 0.0) throw std::runtime_error("Floor division by zero");
                    return std::floor(da / db);
                case OpType::POW: return std::pow(da, db);
                default: throw std::runtime_error("Unknown operator");
            }
        }
    }
};

}

static void replace_string(String& str, const String& from, const String& to) {
    size_t pos = 0;
    while ((pos = str.find(from, pos)) != String::npos) {
        str.replace(pos, from.length(), to);
        pos += to.length();
    }
}

Variant<Int, Double> safe_eval_math(const String& expression) {
    String expr = expression;
    replace_string(expr, "\xC3\xB7", "/");
    replace_string(expr, "\xC3\x97", "*");

    expr.erase(std::remove_if(expr.begin(), expr.end(),
                              [](char c) { return is_whitespace(c); }), expr.end());

    if (expr.empty()) {
        throw std::runtime_error("Empty expression");
    }

    Tokenizer tokenizer(expr);
    std::vector<Tokenizer::Token> tokens = tokenizer.tokenize();

    Parser parser(tokens);
    return parser.parse();
}

}
