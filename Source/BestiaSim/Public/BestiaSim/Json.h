// A small JSON reader for Data/**/*.json (plan B4: the core loads the data itself). Integers only: a fraction or an
// exponent is an error, the core has no floating point.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace bestia {

enum JType : uint8_t { J_NULL, J_BOOL, J_NUM, J_STR, J_ARR, J_OBJ };

struct JNode {
	JType type = J_NULL;
	int64_t num = 0;       // number, or 1/0 for a bool
	int32_t str = -1;      // index into Json::strings (string value)
	int32_t key = -1;      // index into Json::strings (key inside an object)
	int32_t first = -1;    // first child (array, object)
	int32_t next = -1;     // next sibling
	int32_t count = 0;     // children
};

class Json {
public:
	/** Parses text; false with a message in error() when it is not valid integer JSON. */
	bool parse(const char* text, int64_t len);
	const std::string& error() const { return err_; }

	int32_t root() const { return nodes_.empty() ? -1 : 0; }
	const JNode& node(int32_t i) const { return nodes_[static_cast<size_t>(i)]; }
	/** Child of an object by key, -1 when missing or n is not an object. */
	int32_t get(int32_t n, const char* key) const;
	/** i-th child of an array or object, -1 when out of range. */
	int32_t at(int32_t n, int32_t i) const;
	const std::string& str(int32_t n) const;
	const std::string& key(int32_t n) const;
	int64_t num(int32_t n, int64_t fallback = 0) const;
	bool is(int32_t n, JType t) const { return n >= 0 && nodes_[static_cast<size_t>(n)].type == t; }

private:
	int32_t value();
	void skip_ws();
	bool parse_string(std::string& out);
	bool fail(const char* what);

	std::vector<JNode> nodes_;
	std::vector<std::string> strings_;
	std::string err_;
	const char* p_ = nullptr;
	const char* end_ = nullptr;
	const char* begin_ = nullptr;
	int32_t depth_ = 0;
};

} // namespace bestia
