#include "JsonValue.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>

namespace json {

// ===================== JsonValue 생성자/변환 =====================

JsonValue::JsonValue() : type_(JsonType::Null) {}
JsonValue::JsonValue(std::nullptr_t) : type_(JsonType::Null) {}
JsonValue::JsonValue(bool value) : type_(JsonType::Boolean), boolValue_(value) {}
JsonValue::JsonValue(double value) : type_(JsonType::Number), numberValue_(value) {}
JsonValue::JsonValue(int value) : type_(JsonType::Number), numberValue_(static_cast<double>(value)) {}
JsonValue::JsonValue(const std::string& value) : type_(JsonType::String), stringValue_(value) {}
JsonValue::JsonValue(const char* value) : type_(JsonType::String), stringValue_(value) {}
JsonValue::JsonValue(JsonArray value)
    : type_(JsonType::Array), arrayValue_(std::make_shared<JsonArray>(std::move(value))) {}
JsonValue::JsonValue(JsonObject value)
    : type_(JsonType::Object), objectValue_(std::make_shared<JsonObject>(std::move(value))) {}

bool JsonValue::asBool() const {
    if (type_ != JsonType::Boolean) throw JsonParseException("JsonValue is not a boolean");
    return boolValue_;
}

double JsonValue::asNumber() const {
    if (type_ != JsonType::Number) throw JsonParseException("JsonValue is not a number");
    return numberValue_;
}

const std::string& JsonValue::asString() const {
    if (type_ != JsonType::String) throw JsonParseException("JsonValue is not a string");
    return stringValue_;
}

const JsonArray& JsonValue::asArray() const {
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    return *arrayValue_;
}

JsonArray& JsonValue::asArray() {
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    return *arrayValue_;
}

const JsonObject& JsonValue::asObject() const {
    if (type_ != JsonType::Object) throw JsonParseException("JsonValue is not an object");
    return *objectValue_;
}

JsonObject& JsonValue::asObject() {
    if (type_ != JsonType::Object) throw JsonParseException("JsonValue is not an object");
    return *objectValue_;
}

// ===================== object 접근자 =====================

bool JsonValue::contains(const std::string& key) const {
    if (type_ != JsonType::Object) return false;
    for (const auto& pair : *objectValue_) {
        if (pair.first == key) return true;
    }
    return false;
}

JsonValue& JsonValue::operator[](const std::string& key) {
    if (type_ == JsonType::Null) {
        type_ = JsonType::Object;
        objectValue_ = std::make_shared<JsonObject>();
    }
    if (type_ != JsonType::Object) throw JsonParseException("JsonValue is not an object");
    for (auto& pair : *objectValue_) {
        if (pair.first == key) return pair.second;
    }
    objectValue_->emplace_back(key, JsonValue());
    return objectValue_->back().second;
}

const JsonValue& JsonValue::at(const std::string& key) const {
    if (type_ != JsonType::Object) throw JsonParseException("JsonValue is not an object");
    for (const auto& pair : *objectValue_) {
        if (pair.first == key) return pair.second;
    }
    throw JsonParseException("key not found: " + key);
}

bool JsonValue::erase(const std::string& key) {
    if (type_ != JsonType::Object) return false;
    for (auto it = objectValue_->begin(); it != objectValue_->end(); ++it) {
        if (it->first == key) {
            objectValue_->erase(it);
            return true;
        }
    }
    return false;
}

// ===================== array 접근자 =====================

JsonValue& JsonValue::operator[](size_t index) {
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    return arrayValue_->at(index);
}

const JsonValue& JsonValue::at(size_t index) const {
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    return arrayValue_->at(index);
}

void JsonValue::push_back(JsonValue value) {
    if (type_ == JsonType::Null) {
        type_ = JsonType::Array;
        arrayValue_ = std::make_shared<JsonArray>();
    }
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    arrayValue_->push_back(std::move(value));
}

void JsonValue::erase(size_t index) {
    if (type_ != JsonType::Array) throw JsonParseException("JsonValue is not an array");
    arrayValue_->erase(arrayValue_->begin() + static_cast<long long>(index));
}

size_t JsonValue::size() const {
    if (type_ == JsonType::Array) return arrayValue_->size();
    if (type_ == JsonType::Object) return objectValue_->size();
    return 0;
}

// ===================== 직렬화 (dump) =====================

namespace {

void escapeStringInto(const std::string& s, std::string& out) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += static_cast<char>(c);
                }
        }
    }
    out += '"';
}

void formatNumberInto(double value, std::string& out) {
    if (value == static_cast<long long>(value) &&
        std::abs(value) < 1e15) {
        out += std::to_string(static_cast<long long>(value));
    } else {
        std::ostringstream oss;
        oss << value;
        out += oss.str();
    }
}

void appendIndent(std::string& out, int indent, int depth) {
    if (indent >= 0) {
        out += '\n';
        out.append(static_cast<size_t>(indent) * static_cast<size_t>(depth), ' ');
    }
}

}  // namespace

void JsonValue::dumpInternal(std::string& out, int indent, int depth) const {
    switch (type_) {
        case JsonType::Null:
            out += "null";
            break;
        case JsonType::Boolean:
            out += boolValue_ ? "true" : "false";
            break;
        case JsonType::Number:
            formatNumberInto(numberValue_, out);
            break;
        case JsonType::String:
            escapeStringInto(stringValue_, out);
            break;
        case JsonType::Array: {
            if (arrayValue_->empty()) {
                out += "[]";
                break;
            }
            out += '[';
            bool first = true;
            for (const auto& item : *arrayValue_) {
                if (!first) out += ',';
                first = false;
                appendIndent(out, indent, depth + 1);
                item.dumpInternal(out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out += ']';
            break;
        }
        case JsonType::Object: {
            if (objectValue_->empty()) {
                out += "{}";
                break;
            }
            out += '{';
            bool first = true;
            for (const auto& pair : *objectValue_) {
                if (!first) out += ',';
                first = false;
                appendIndent(out, indent, depth + 1);
                escapeStringInto(pair.first, out);
                out += ':';
                if (indent >= 0) out += ' ';
                pair.second.dumpInternal(out, indent, depth + 1);
            }
            appendIndent(out, indent, depth);
            out += '}';
            break;
        }
    }
}

std::string JsonValue::dump(int indent) const {
    std::string out;
    dumpInternal(out, indent, 0);
    return out;
}

// ===================== 파서 =====================

namespace {

class Parser {
public:
    explicit Parser(const std::string& text) : text_(text), pos_(0) {}

    JsonValue parseValue() {
        skipWhitespace();
        if (pos_ >= text_.size()) fail("예상치 못한 입력의 끝");

        char c = text_[pos_];
        switch (c) {
            case '{': return parseObject();
            case '[': return parseArray();
            case '"': return JsonValue(parseString());
            case 't':
            case 'f': return parseBool();
            case 'n': return parseNull();
            default: return parseNumber();
        }
    }

    void expectEndOfInput() {
        skipWhitespace();
        if (pos_ != text_.size()) fail("종료 후 남는 문자가 있음");
    }

private:
    const std::string& text_;
    size_t pos_;

    [[noreturn]] void fail(const std::string& message) const {
        throw JsonParseException(message + " (위치: " + std::to_string(pos_) + ")");
    }

    char peek() const { return text_[pos_]; }

    char advance() { return text_[pos_++]; }

    void skipWhitespace() {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
                ++pos_;
            } else {
                break;
            }
        }
    }

    void expectChar(char expected) {
        if (pos_ >= text_.size() || text_[pos_] != expected) {
            fail(std::string("'") + expected + "' 문자가 필요함");
        }
        ++pos_;
    }

    bool matchLiteral(const char* literal) {
        size_t len = std::strlen(literal);
        if (text_.compare(pos_, len, literal) == 0) {
            pos_ += len;
            return true;
        }
        return false;
    }

    JsonValue parseObject() {
        expectChar('{');
        JsonObject obj;
        skipWhitespace();
        if (pos_ < text_.size() && peek() == '}') {
            ++pos_;
            return JsonValue(std::move(obj));
        }
        while (true) {
            skipWhitespace();
            if (pos_ >= text_.size() || peek() != '"') fail("객체의 key는 문자열이어야 함");
            std::string key = parseString();
            skipWhitespace();
            expectChar(':');
            JsonValue value = parseValue();
            obj.emplace_back(std::move(key), std::move(value));
            skipWhitespace();
            if (pos_ >= text_.size()) fail("객체가 닫히지 않음");
            char c = advance();
            if (c == ',') continue;
            if (c == '}') break;
            fail("',' 또는 '}' 문자가 필요함");
        }
        return JsonValue(std::move(obj));
    }

    JsonValue parseArray() {
        expectChar('[');
        JsonArray arr;
        skipWhitespace();
        if (pos_ < text_.size() && peek() == ']') {
            ++pos_;
            return JsonValue(std::move(arr));
        }
        while (true) {
            arr.push_back(parseValue());
            skipWhitespace();
            if (pos_ >= text_.size()) fail("배열이 닫히지 않음");
            char c = advance();
            if (c == ',') continue;
            if (c == ']') break;
            fail("',' 또는 ']' 문자가 필요함");
        }
        return JsonValue(std::move(arr));
    }

    std::string parseString() {
        expectChar('"');
        std::string result;
        while (true) {
            if (pos_ >= text_.size()) fail("문자열이 닫히지 않음");
            char c = advance();
            if (c == '"') break;
            if (c == '\\') {
                if (pos_ >= text_.size()) fail("잘못된 이스케이프 시퀀스");
                char esc = advance();
                switch (esc) {
                    case '"': result += '"'; break;
                    case '\\': result += '\\'; break;
                    case '/': result += '/'; break;
                    case 'b': result += '\b'; break;
                    case 'f': result += '\f'; break;
                    case 'n': result += '\n'; break;
                    case 'r': result += '\r'; break;
                    case 't': result += '\t'; break;
                    case 'u': {
                        if (pos_ + 4 > text_.size()) fail("잘못된 \\u 유니코드 이스케이프");
                        unsigned int codepoint = 0;
                        for (int i = 0; i < 4; ++i) {
                            char hexChar = advance();
                            codepoint <<= 4;
                            if (hexChar >= '0' && hexChar <= '9') codepoint |= (hexChar - '0');
                            else if (hexChar >= 'a' && hexChar <= 'f') codepoint |= (hexChar - 'a' + 10);
                            else if (hexChar >= 'A' && hexChar <= 'F') codepoint |= (hexChar - 'A' + 10);
                            else fail("잘못된 16진수 문자");
                        }
                        // 간단한 UTF-8 인코딩 (서로게이트 페어는 처리하지 않음)
                        if (codepoint < 0x80) {
                            result += static_cast<char>(codepoint);
                        } else if (codepoint < 0x800) {
                            result += static_cast<char>(0xC0 | (codepoint >> 6));
                            result += static_cast<char>(0x80 | (codepoint & 0x3F));
                        } else {
                            result += static_cast<char>(0xE0 | (codepoint >> 12));
                            result += static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
                            result += static_cast<char>(0x80 | (codepoint & 0x3F));
                        }
                        break;
                    }
                    default: fail("알 수 없는 이스케이프 문자");
                }
            } else {
                result += c;
            }
        }
        return result;
    }

    JsonValue parseBool() {
        if (matchLiteral("true")) return JsonValue(true);
        if (matchLiteral("false")) return JsonValue(false);
        fail("true/false 리터럴이 아님");
    }

    JsonValue parseNull() {
        if (matchLiteral("null")) return JsonValue(nullptr);
        fail("null 리터럴이 아님");
    }

    JsonValue parseNumber() {
        size_t start = pos_;
        if (pos_ < text_.size() && peek() == '-') ++pos_;
        if (pos_ >= text_.size() || !isDigit(peek())) fail("숫자 형식이 잘못됨");
        while (pos_ < text_.size() && isDigit(peek())) ++pos_;
        if (pos_ < text_.size() && peek() == '.') {
            ++pos_;
            if (pos_ >= text_.size() || !isDigit(peek())) fail("소수점 뒤에 숫자가 필요함");
            while (pos_ < text_.size() && isDigit(peek())) ++pos_;
        }
        if (pos_ < text_.size() && (peek() == 'e' || peek() == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (peek() == '+' || peek() == '-')) ++pos_;
            if (pos_ >= text_.size() || !isDigit(peek())) fail("지수 표기 뒤에 숫자가 필요함");
            while (pos_ < text_.size() && isDigit(peek())) ++pos_;
        }
        std::string numberText = text_.substr(start, pos_ - start);
        return JsonValue(std::stod(numberText));
    }

    static bool isDigit(char c) { return c >= '0' && c <= '9'; }
};

}  // namespace

JsonValue parse(const std::string& text) {
    Parser parser(text);
    JsonValue value = parser.parseValue();
    parser.expectEndOfInput();
    return value;
}

JsonValue parseFile(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw JsonParseException("파일을 열 수 없음: " + path);
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return parse(buffer.str());
}

void saveFile(const std::string& path, const JsonValue& value, int indent) {
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw JsonParseException("파일을 쓸 수 없음: " + path);
    file << value.dump(indent);
}

}  // namespace json
