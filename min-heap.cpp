#include <iostream>
#include <vector>
#include <string>
#include <unordered_map>
#include <queue>
#include <memory>
#include <chrono>
#include <thread>
#include "sqlite3.h"
using namespace std;

// --------------------------- Mock Hash Function -----------------
string hash_func(const string &str) {
    return to_string(hash<string>()(str));
}

// --------------------------- Node -----------------------------
struct Node {
    string hash;
    unique_ptr<Node> left;
    unique_ptr<Node> right;
    string data; // only for leaves
    Node(string h="", string d="") : hash(move(h)), data(move(d)) {}
};

// --------------------------- SQLite Helper -------------------
sqlite3* db;

// Open DB
bool openDB(const string &name="smt_heap.db") {
    return sqlite3_open(name.c_str(), &db) == SQLITE_OK;
}

// Close DB
void closeDB() { sqlite3_close(db); }

// Execute SQL
void execSQL(const string &sql) {
    char* errMsg = nullptr;
    if (sqlite3_exec(db, sql.c_str(), 0, 0, &errMsg) != SQLITE_OK) {
        cerr << "SQL Error: " << errMsg << "\n";
        sqlite3_free(errMsg);
    }
}

// Insert Node
void insertNodeToDB(const Node* node) {
    string sql = "INSERT OR REPLACE INTO nodes(hash, left_hash, right_hash, data) VALUES('"+
        node->hash+"','"+(node->left ? node->left->hash : "")+"','"+
        (node->right ? node->right->hash : "")+"','"+node->data+"');";
    execSQL(sql);
}

// Fetch Node from DB
Node* fetchNodeFromDB(const string &hash) {
    string sql = "SELECT hash, left_hash, right_hash, data FROM nodes WHERE hash='"+hash+"';";
    sqlite3_stmt* stmt;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) return nullptr;
    Node* n = nullptr;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        string h = reinterpret_cast<const char*>(sqlite3_column_text(stmt,0));
        string d = reinterpret_cast<const char*>(sqlite3_column_text(stmt,3));
        n = new Node(h,d);
    }
    sqlite3_finalize(stmt);
    std::this_thread::sleep_for(std::chrono::microseconds(7)); // simulate disk latency
    return n;
}

// --------------------------- Heap Cache ------------------------
struct HeapEntry {
    string key;
    Node* node;
    long long timestamp;
    bool operator>(const HeapEntry &o) const { return timestamp > o.timestamp; }
};

class HeapCache {
    int capacity;
    long long current_time = 0;
    priority_queue<HeapEntry, vector<HeapEntry>, greater<HeapEntry>> pq;
    unordered_map<string, HeapEntry> map;
public:
    explicit HeapCache(int cap) : capacity(max(1,cap)) {}

    bool get(const string &key, Node* &value) {
        if (map.find(key) == map.end()) return false;
        current_time++;
        HeapEntry updated{key, map[key].node, current_time};
        pq.push(updated);
        map[key] = updated;
        value = map[key].node;
        return true;
    }

    void put(const string &key, Node* value) {
        current_time++;
        if (map.size() >= (size_t)capacity) {
            while (!pq.empty()) {
                HeapEntry top = pq.top();
                if (map[top.key].timestamp == top.timestamp) {
                    map.erase(top.key);
                    pq.pop();
                    break;
                }
                pq.pop();
            }
        }
        HeapEntry e{key, value, current_time};
        pq.push(e);
        map[key] = e;
    }

    size_t size() const { return map.size(); }
};

// --------------------------- Heap Cached SMT --------------------
class HeapCSMT {
    unique_ptr<Node> root;
    unordered_map<string, Node*> pinnedNodes;
    HeapCache heapCache;
public:
    int dbLookupsCount = 0;

    explicit HeapCSMT(int cacheSize=100) : heapCache(cacheSize) {}

    unique_ptr<Node> build(const vector<string> &leaves, int level=0) {
        if (leaves.empty()) return make_unique<Node>(hash_func(""));
        if (leaves.size() == 1) {
            auto n = make_unique<Node>(hash_func(leaves[0]), leaves[0]);
            insertNodeToDB(n.get());
            return n;
        }

        size_t mid = leaves.size()/2;
        auto left = build(vector<string>(leaves.begin(), leaves.begin()+mid), level+1);
        auto right = build(vector<string>(leaves.begin()+mid, leaves.end()), level+1);

        string combined = left->hash + right->hash;
        auto parent = make_unique<Node>(hash_func(combined));
        parent->left = move(left);
        parent->right = move(right);
        insertNodeToDB(parent.get());

        // Cache management
        if (level < 4) pinnedNodes[parent->hash] = parent.get();
        else heapCache.put(parent->hash, parent.get());

        return parent;
    }

    void buildTree(const vector<string> &leaves) { root = build(leaves); }

    Node* getNode(const string &hash, int level) {
        if (level < 4 && pinnedNodes.count(hash)) return pinnedNodes[hash];
        Node* n;
        if (heapCache.get(hash, n)) return n;
        n = fetchNodeFromDB(hash);
        if (n) {
            dbLookupsCount++;
            heapCache.put(hash, n);
        }
        return n;
    }

    void generateProof(Node* node, vector<string> &proof, const string &target, int level=0) {
        if (!node || (!node->left && !node->right)) return;
        string targetHash = hash_func(target);
        Node* left = getNode(node->left->hash, level+1);
        Node* right = getNode(node->right->hash, level+1);
        if (targetHash < left->hash) {
            proof.push_back(right ? right->hash : hash_func(""));
            generateProof(left, proof, target, level+1);
        } else {
            proof.push_back(left ? left->hash : hash_func(""));
            generateProof(right, proof, target, level+1);
        }
    }

    vector<string> getProof(const string &target) {
        vector<string> proof;
        if (root) generateProof(root.get(), proof, target);
        return proof;
    }

    string getRoot() const { return root ? root->hash : hash_func(""); }
    size_t cacheCount() const { return heapCache.size(); }
    size_t pinnedCount() const { return pinnedNodes.size(); }
};



// --------------------------- Main Benchmark ---------------------------
int main(int argc, char *argv[]) {
    openDB();
    execSQL("DROP TABLE IF EXISTS nodes;");
    execSQL("CREATE TABLE nodes(hash TEXT PRIMARY KEY, left_hash TEXT, right_hash TEXT, data TEXT);");

    int N = 64;
    if (argc > 1) N = stoi(argv[1]);
    int cache = 100;
    if(argc > 2) cache = stoi(argv[2]);

    vector<string> leaves;
    for (int i = 0; i < N; i++) leaves.push_back("tx" + to_string(i));

    // --- HeapCSMT ---
    HeapCSMT hcsmt(cache);
    auto start = chrono::high_resolution_clock::now();
    hcsmt.buildTree(leaves);
    auto end = chrono::high_resolution_clock::now();
    cout << "HeapCSMT build time: "
         << chrono::duration_cast<chrono::milliseconds>(end-start).count() << " ms\n";
    auto proofStart = chrono::high_resolution_clock::now();
    for (auto &tx : leaves) hcsmt.getProof(tx);
    auto proofEnd = chrono::high_resolution_clock::now();
    cout << "HeapCSMT total proof generation time for " << N << " proofs: "
         << chrono::duration_cast<chrono::milliseconds>(proofEnd-proofStart).count() << " ms\n";
    cout << "HeapCSMT Root hash: " << hcsmt.getRoot() << "\n";
    cout<<"min-heap dblookups: "<<hcsmt.dbLookupsCount;
    closeDB();
}