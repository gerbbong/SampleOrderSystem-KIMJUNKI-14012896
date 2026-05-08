#include "DataManager.h"
#include <fstream>
#include <sstream>
#include <cstdio>
#include <cstring>

// ============================================================
//  미니 JSON 파서
// ============================================================
struct JVal {
    enum class T { Null, Bool, Num, Str, Arr, Obj } type = T::Null;
    bool   bv = false;
    double nv = 0.0;
    std::string sv;
    std::vector<JVal> av;
    std::vector<std::pair<std::string, JVal>> ov; // ordered key-value

    bool has(const std::string& k) const {
        for (auto& p : ov) if (p.first == k) return true;
        return false;
    }
    const JVal& get(const std::string& k) const {
        for (auto& p : ov) if (p.first == k) return p.second;
        static JVal nil; return nil;
    }
    int    asInt()    const { return (int)nv; }
    double asDouble() const { return nv; }
    const std::string& asStr() const { return sv; }
    const std::vector<JVal>& asArr() const { return av; }
};

static void skipWS(const std::string& s, size_t& i) {
    while (i < s.size() && (s[i]==' '||s[i]=='\t'||s[i]=='\r'||s[i]=='\n')) i++;
}

static std::string parseStr(const std::string& s, size_t& i) {
    i++; // skip opening "
    std::string r;
    while (i < s.size() && s[i] != '"') {
        if (s[i] == '\\' && i + 1 < s.size()) {
            i++;
            switch (s[i]) {
            case '"':  r += '"';  break;
            case '\\': r += '\\'; break;
            case 'n':  r += '\n'; break;
            case 't':  r += '\t'; break;
            default:   r += s[i]; break;
            }
        } else {
            r += s[i];
        }
        i++;
    }
    if (i < s.size()) i++; // skip closing "
    return r;
}

static JVal parseVal(const std::string& s, size_t& i);

static JVal parseObj(const std::string& s, size_t& i) {
    JVal v; v.type = JVal::T::Obj;
    i++; // skip {
    skipWS(s, i);
    while (i < s.size() && s[i] != '}') {
        if (s[i] == ',') { i++; skipWS(s, i); continue; }
        if (s[i] != '"') { i++; continue; }
        std::string key = parseStr(s, i);
        skipWS(s, i);
        if (i < s.size() && s[i] == ':') i++;
        skipWS(s, i);
        v.ov.push_back({ key, parseVal(s, i) });
        skipWS(s, i);
    }
    if (i < s.size()) i++; // skip }
    return v;
}

static JVal parseArr(const std::string& s, size_t& i) {
    JVal v; v.type = JVal::T::Arr;
    i++; // skip [
    skipWS(s, i);
    while (i < s.size() && s[i] != ']') {
        if (s[i] == ',') { i++; skipWS(s, i); continue; }
        v.av.push_back(parseVal(s, i));
        skipWS(s, i);
    }
    if (i < s.size()) i++; // skip ]
    return v;
}

static JVal parseVal(const std::string& s, size_t& i) {
    skipWS(s, i);
    if (i >= s.size()) return JVal{};
    if (s[i] == '{') return parseObj(s, i);
    if (s[i] == '[') return parseArr(s, i);
    if (s[i] == '"') {
        JVal v; v.type = JVal::T::Str; v.sv = parseStr(s, i); return v;
    }
    if (s[i] == 't') { i += 4; JVal v; v.type = JVal::T::Bool; v.bv = true;  return v; }
    if (s[i] == 'f') { i += 5; JVal v; v.type = JVal::T::Bool; v.bv = false; return v; }
    if (s[i] == 'n') { i += 4; return JVal{}; }
    // number
    JVal v; v.type = JVal::T::Num;
    size_t start = i;
    if (s[i] == '-') i++;
    while (i < s.size() && (isdigit((unsigned char)s[i]) || s[i]=='.' || s[i]=='e' || s[i]=='E' || s[i]=='+' || (s[i]=='-' && i>start)))
        i++;
    try { v.nv = std::stod(s.substr(start, i - start)); } catch (...) {}
    return v;
}

static JVal parseJson(const std::string& text) {
    size_t i = 0;
    return parseVal(text, i);
}

// ============================================================
//  JSON 직렬화 (Data 파일 형식 유지: productionQueue = 시료 목록)
// ============================================================
static std::string escapeStr(const std::string& s) {
    std::string r;
    for (char c : s) {
        if (c == '"')  r += "\\\"";
        else if (c == '\\') r += "\\\\";
        else if (c == '\n') r += "\\n";
        else if (c == '\t') r += "\\t";
        else r += c;
    }
    return r;
}

static std::string fmtDouble(double v) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%g", v);
    return buf;
}

// ============================================================
//  DataManager 구현
// ============================================================
bool DataManager::load(const std::string& filename, AppData& data) {
    std::ifstream f(filename);
    if (!f.is_open()) return false;

    std::ostringstream ss;
    ss << f.rdbuf();
    std::string text = ss.str();

    JVal root = parseJson(text);
    if (root.type != JVal::T::Obj) return false;

    // lastOrderNum
    if (root.has("lastOrderNum"))
        data.lastOrderNum = root.get("lastOrderNum").asInt();

    // 시료 목록 — Data 파일에서는 "productionQueue" 키를 사용
    auto loadSamples = [&](const JVal& arr) {
        for (auto& item : arr.asArr()) {
            if (item.type != JVal::T::Obj) continue;
            Sample s;
            s.id                = item.get("id").asStr();
            s.name              = item.get("name").asStr();
            s.avgProductionTime = item.get("avgProductionTime").asDouble();
            s.yieldRate         = item.get("yieldRate").asDouble();
            s.inventory         = item.get("inventory").asInt();
            if (!s.id.empty()) data.samples.push_back(s);
        }
    };

    // "samples"가 비어 있으면 "productionQueue"에서 시료 로드 (Data1~4 형식)
    bool samplesLoaded = false;
    if (root.has("samples") && root.get("samples").type == JVal::T::Arr
        && !root.get("samples").asArr().empty()) {
        loadSamples(root.get("samples"));
        samplesLoaded = true;
    }
    if (!samplesLoaded && root.has("productionQueue")
        && root.get("productionQueue").type == JVal::T::Arr) {
        loadSamples(root.get("productionQueue"));
    }

    // 주문 목록
    if (root.has("orders") && root.get("orders").type == JVal::T::Arr) {
        for (auto& item : root.get("orders").asArr()) {
            if (item.type != JVal::T::Obj) continue;
            Order o;
            o.orderNumber = item.get("orderNumber").asStr();
            o.customer    = item.get("customer").asStr();
            o.sampleId    = item.get("sampleId").asStr();
            o.quantity    = item.get("quantity").asInt();
            o.status      = stringToOrderStatus(item.get("status").asStr());
            o.createdAt   = item.get("createdAt").asStr();
            if (!o.orderNumber.empty()) data.orders.push_back(o);
        }
    }

    // PRODUCING 상태 주문을 생산 큐에 재등록 (재시작 시 복원)
    for (auto& o : data.orders) {
        if (o.status == OrderStatus::PRODUCING) {
            Sample* s = data.getSampleById(o.sampleId);
            if (!s) continue;
            int shortage = o.quantity; // 재시작 시 재고 = 0이므로 전체 생산
            int actualProd = (int)std::ceil((double)shortage / (s->yieldRate * 0.9));
            ProductionJob job;
            job.orderNumber    = o.orderNumber;
            job.sampleId       = o.sampleId;
            job.actualProdCount= actualProd;
            job.shortage       = shortage;
            job.producedCount  = 0;
            job.secPerItem     = s->avgProductionTime;
            job.started        = false;
            data.prodQueue.push_back(job);
        }
    }

    return true;
}

bool DataManager::save(const std::string& filename, const AppData& data) {
    std::string json = "{\n";
    json += "  \"lastOrderNum\": " + std::to_string(data.lastOrderNum) + ",\n";

    // orders
    json += "  \"orders\": [\n";
    for (size_t i = 0; i < data.orders.size(); i++) {
        const auto& o = data.orders[i];
        json += "    {\n";
        json += "      \"createdAt\": \""    + escapeStr(o.createdAt)              + "\",\n";
        json += "      \"customer\": \""     + escapeStr(o.customer)               + "\",\n";
        json += "      \"orderNumber\": \""  + o.orderNumber                       + "\",\n";
        json += "      \"quantity\": "       + std::to_string(o.quantity)          + ",\n";
        json += "      \"sampleId\": \""     + o.sampleId                          + "\",\n";
        json += "      \"status\": \""       + orderStatusToString(o.status)       + "\"\n";
        json += "    }";
        if (i + 1 < data.orders.size()) json += ",";
        json += "\n";
    }
    json += "  ],\n";

    // productionQueue = 시료 목록 (Data 파일 호환 형식)
    json += "  \"productionQueue\": [\n";
    for (size_t i = 0; i < data.samples.size(); i++) {
        const auto& s = data.samples[i];
        json += "    {\n";
        json += "      \"avgProductionTime\": " + fmtDouble(s.avgProductionTime)   + ",\n";
        json += "      \"id\": \""               + s.id                             + "\",\n";
        json += "      \"inventory\": "          + std::to_string(s.inventory)      + ",\n";
        json += "      \"name\": \""             + escapeStr(s.name)                + "\",\n";
        json += "      \"yieldRate\": "          + fmtDouble(s.yieldRate)           + "\n";
        json += "    }";
        if (i + 1 < data.samples.size()) json += ",";
        json += "\n";
    }
    json += "  ],\n";

    json += "  \"samples\": []\n";
    json += "}\n";

    std::ofstream f(filename);
    if (!f.is_open()) return false;
    f << json;
    return true;
}
