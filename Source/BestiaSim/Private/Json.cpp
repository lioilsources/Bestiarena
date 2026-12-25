#pragma STDC FP_CONTRACT OFF
#include "BestiaSim/Json.h"

namespace bestia {

namespace {
const std::string kEmpty;
}

bool Json::fail(const char* what) {
	if (err_.empty()) {
		int32_t line = 1;
		for (const char* c = begin_; c < p_ && c < end_; ++c) line += *c == '\n' ? 1 : 0;
		err_ = std::string(what) + " at line " + std::to_string(line);
	}
	return false;
}

void Json::skip_ws() {
	while (p_ < end_ && (*p_ == ' ' || *p_ == '\n' || *p_ == '\r' || *p_ == '\t')) ++p_;
}

bool Json::parse_string(std::string& out) {
	if (p_ >= end_ || *p_ != '"') return fail("string expected");
	++p_;
	while (p_ < end_ && *p_ != '"') {
		char c = *p_++;
		if (c == '\\') {
			if (p_ >= end_) return fail("bad escape");
			const char e = *p_++;
			switch (e) {
			case 'n': c = '\n'; break;
			case 't': c = '\t'; break;
			case 'r': c = '\r'; break;
			case 'b': c = '\b'; break;
			case 'f': c = '\f'; break;
			case '"': case '\\': case '/': c = e; break;
			case 'u': // only ASCII escapes are needed in the data
				if (end_ - p_ < 4) return fail("bad escape");
				p_ += 4;
				c = '?';
				break;
			default: return fail("bad escape");
			}
		}
		out.push_back(c);
	}
	if (p_ >= end_) return fail("unterminated string");
	++p_;
	return true;
}

int32_t Json::value() {
	if (++depth_ > 64) {
		fail("nesting too deep");
		return -1;
	}
	skip_ws();
	if (p_ >= end_) {
		fail("value expected");
		return -1;
	}
	const int32_t idx = static_cast<int32_t>(nodes_.size());
	nodes_.push_back(JNode{});
	const char c = *p_;
	if (c == '{' || c == '[') {
		const bool obj = c == '{';
		nodes_[idx].type = obj ? J_OBJ : J_ARR;
		++p_;
		skip_ws();
		int32_t last = -1;
		if (p_ < end_ && *p_ == (obj ? '}' : ']')) {
			++p_;
		} else {
			for (;;) {
				int32_t key = -1;
				if (obj) {
					skip_ws();
					std::string k;
					if (!parse_string(k)) return -1;
					key = static_cast<int32_t>(strings_.size());
					strings_.push_back(k);
					skip_ws();
					if (p_ >= end_ || *p_ != ':') {
						fail("':' expected");
						return -1;
					}
					++p_;
				}
				const int32_t child = value();
				if (child < 0) return -1;
				nodes_[child].key = key;
				if (last < 0) nodes_[idx].first = child;
				else nodes_[last].next = child;
				last = child;
				++nodes_[idx].count;
				skip_ws();
				if (p_ < end_ && *p_ == ',') {
					++p_;
					continue;
				}
				if (p_ < end_ && *p_ == (obj ? '}' : ']')) {
					++p_;
					break;
				}
				fail(obj ? "',' or '}' expected" : "',' or ']' expected");
				return -1;
			}
		}
	} else if (c == '"') {
		std::string s;
		if (!parse_string(s)) return -1;
		nodes_[idx].type = J_STR;
		nodes_[idx].str = static_cast<int32_t>(strings_.size());
		strings_.push_back(s);
	} else if (c == '-' || (c >= '0' && c <= '9')) {
		const bool neg = c == '-';
		if (neg) ++p_;
		int64_t v = 0;
		int32_t digits = 0;
		while (p_ < end_ && *p_ >= '0' && *p_ <= '9') {
			v = v * 10 + (*p_++ - '0');
			if (++digits > 15) {
				fail("number too large");
				return -1;
			}
		}
		if (digits == 0) {
			fail("digit expected");
			return -1;
		}
		if (p_ < end_ && (*p_ == '.' || *p_ == 'e' || *p_ == 'E')) {
			fail("only integers are allowed (millimetres, frames, per mille)");
			return -1;
		}
		nodes_[idx].type = J_NUM;
		nodes_[idx].num = neg ? -v : v;
	} else if (end_ - p_ >= 4 && std::string(p_, 4) == "true") {
		p_ += 4;
		nodes_[idx].type = J_BOOL;
		nodes_[idx].num = 1;
	} else if (end_ - p_ >= 5 && std::string(p_, 5) == "false") {
		p_ += 5;
		nodes_[idx].type = J_BOOL;
	} else if (end_ - p_ >= 4 && std::string(p_, 4) == "null") {
		p_ += 4;
	} else {
		fail("unexpected character");
		return -1;
	}
	--depth_;
	return idx;
}

bool Json::parse(const char* text, int64_t len) {
	nodes_.clear();
	strings_.clear();
	err_.clear();
	begin_ = p_ = text;
	end_ = text + len;
	depth_ = 0;
	if (value() < 0) return false;
	skip_ws();
	if (p_ != end_) return fail("trailing characters");
	return true;
}

int32_t Json::get(int32_t n, const char* k) const {
	if (!is(n, J_OBJ)) return -1;
	for (int32_t c = nodes_[n].first; c >= 0; c = nodes_[c].next) {
		if (strings_[nodes_[c].key] == k) return c;
	}
	return -1;
}

int32_t Json::at(int32_t n, int32_t i) const {
	if (n < 0 || (nodes_[n].type != J_ARR && nodes_[n].type != J_OBJ)) return -1;
	int32_t c = nodes_[n].first;
	while (c >= 0 && i-- > 0) c = nodes_[c].next;
	return c;
}

const std::string& Json::str(int32_t n) const { return is(n, J_STR) ? strings_[nodes_[n].str] : kEmpty; }
const std::string& Json::key(int32_t n) const { return n >= 0 && nodes_[n].key >= 0 ? strings_[nodes_[n].key] : kEmpty; }
int64_t Json::num(int32_t n, int64_t fallback) const {
	return n >= 0 && (nodes_[n].type == J_NUM || nodes_[n].type == J_BOOL) ? nodes_[n].num : fallback;
}

} // namespace bestia
