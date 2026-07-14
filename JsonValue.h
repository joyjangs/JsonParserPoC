#pragma once
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace json {

class JsonValue;

using JsonArray = std::vector<JsonValue>;
// 삽입 순서를 보존하기 위해 map 대신 vector<pair>를 사용한다.
using JsonObject = std::vector<std::pair<std::string, JsonValue>>;

enum class JsonType { Null, Boolean, Number, String, Array, Object };

class JsonParseException : public std::runtime_error {
public:
    explicit JsonParseException(const std::string& message) : std::runtime_error(message) {}
};

class JsonValue {
public:
    JsonValue();
    JsonValue(std::nullptr_t);
    JsonValue(bool value);
    JsonValue(double value);
    JsonValue(int value);
    JsonValue(const std::string& value);
    JsonValue(const char* value);
    JsonValue(JsonArray value);
    JsonValue(JsonObject value);

    JsonType type() const { return type_; }
    bool isNull() const { return type_ == JsonType::Null; }
    bool isBool() const { return type_ == JsonType::Boolean; }
    bool isNumber() const { return type_ == JsonType::Number; }
    bool isString() const { return type_ == JsonType::String; }
    bool isArray() const { return type_ == JsonType::Array; }
    bool isObject() const { return type_ == JsonType::Object; }

    bool asBool() const;
    double asNumber() const;
    const std::string& asString() const;
    const JsonArray& asArray() const;
    JsonArray& asArray();
    const JsonObject& asObject() const;
    JsonObject& asObject();

    // ---- object 전용 접근자 ----
    bool contains(const std::string& key) const;
    JsonValue& operator[](const std::string& key);
    const JsonValue& at(const std::string& key) const;
    bool erase(const std::string& key);

    // ---- array 전용 접근자 ----
    JsonValue& operator[](size_t index);
    const JsonValue& at(size_t index) const;
    void push_back(JsonValue value);
    void erase(size_t index);
    size_t size() const;

    std::string dump(int indent = -1) const;

private:
    JsonType type_ = JsonType::Null;
    bool boolValue_ = false;
    double numberValue_ = 0.0;
    std::string stringValue_;
    std::shared_ptr<JsonArray> arrayValue_;
    std::shared_ptr<JsonObject> objectValue_;

    void dumpInternal(std::string& out, int indent, int depth) const;
};

JsonValue parse(const std::string& text);
JsonValue parseFile(const std::string& path);
void saveFile(const std::string& path, const JsonValue& value, int indent = 2);

}  // namespace json
