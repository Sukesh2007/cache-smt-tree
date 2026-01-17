#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <memory>
#include <chrono>
#include <thread>
#include "sqlite3.h"

using namespace std;

// --------------------------- Hash Function -----------------
string hash_func(const string &str) {
    return to_string(hash<string>()(str));
}

// --------------------------- Node -----------------------------
struct Node {
    string hash;
    unique_ptr<Node> left;
    unique_ptr<Node> right;
    string data;
    Node(string h = "", string d = "") : hash(move(h)), data(move(d)) {}
};

// --------------------------- AVL Cache (map-based) ------------------------
template<typename K, typename V>
class AVLCache {
    int capacity;
    map<long long, K> order; // timestamp -> key
    map<K, pair<V, long long>> cache;
    long long counter = 0;

public:
    
    explicit AVLCache(int cap) : capacity(max(1, cap)) {}

    bool get(const K &key, V &value) {
        auto it = cache.find(key);
        if (it == cache.end()) return false;

        // Update access time
        order.erase(it->second.second);
        counter++;
        order[counter] = key;
        it->second.second = counter;

        value = it->second.first;
        return true;
    }

    void put(const K &key, V value) {
        auto it = cache.find(key);
        counter++;
        if (it != cache.end()) {
            // Update existing
            order.erase(it->second.second);
        } else if ((int)cache.size() >= capacity) {
            // Evict least recently used
            auto oldest = order.begin();
            cache.erase(oldest->second);
            order.erase(oldest);
        }
        order[counter] = key;
        cache[key] = {value, counter};
    }

    size_t size() const { return cache.size(); }
};

// --------------------------- SQLite Helper -------------------
sqlite3 *db;

bool openDB(const string &name = "smt.db") {
    return sqlite3_open(name.c_str(), &db) == SQLITE_OK;
}

void closeDB() { sqlite3_close(db); }

void execSQL(const string &sql) {
    char *errMsg = nullptr;
    if (sqlite3_exec(db, sql.c_str(), 0, 0, &errMsg) != SQLITE_OK) {
        cerr << "SQL Error: " << errMsg << "\n";
        sqlite3_free(errMsg);
    }
}

void insertNodeToDB(const Node *node) {
    string sql =
        "INSERT OR REPLACE INTO nodes(hash, left_hash, right_hash, data) VALUES('" +
        node->hash + "','" +
        (node->left ? node->left->hash : "") + "','" +
        (node->right ? node->right->hash : "") + "','" +
        node->data + "');";
    execSQL(sql);
}

Node *fetchNodeFromDB(const string &hash) {

    string sql = "SELECT hash, left_hash, right_hash, data FROM nodes WHERE hash='" + hash + "';";
    sqlite3_stmt *stmt;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &stmt, nullptr) != SQLITE_OK) return nullptr;
    Node *n = nullptr;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        string h = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0));
        string d = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 3));
        n = new Node(h, d);
    }
    sqlite3_finalize(stmt);
    std::this_thread::sleep_for(std::chrono::microseconds(7)); // simulate disk delay
    return n;
}

// --------------------------- Cached Sparse Merkle Tree (AVL Cache) --------------------
class CSMT_AVL {
    unique_ptr<Node> root;
    map<string, Node *> pinnedNodes;
    AVLCache<string, Node *> midCache;

public:
    int dbLookupsCount = 0;

    explicit CSMT_AVL(int midSize = 100) : midCache(midSize) {}

    unique_ptr<Node> build(const vector<string> &leaves, int level = 0) {
        if (leaves.empty()) return make_unique<Node>(hash_func(""));
        if (leaves.size() == 1) {
            auto n = make_unique<Node>(hash_func(leaves[0]), leaves[0]);
            insertNodeToDB(n.get());
            return n;
        }

        size_t mid = leaves.size() / 2;
        auto left = build(vector<string>(leaves.begin(), leaves.begin() + mid), level + 1);
        auto right = build(vector<string>(leaves.begin() + mid, leaves.end()), level + 1);

        string combined = left->hash + right->hash;
        auto parent = make_unique<Node>(hash_func(combined));
        parent->left = move(left);
        parent->right = move(right);

        insertNodeToDB(parent.get());

        if (level < 4) pinnedNodes[parent->hash] = parent.get();
        else midCache.put(parent->hash, parent.get());

        return parent;
    }

    void buildTree(const vector<string> &leaves) { root = build(leaves); }

    Node *getNode(const string &hash, int level) {
        if (level < 4 && pinnedNodes.count(hash)) return pinnedNodes[hash];
        Node *n;
        if (midCache.get(hash, n)) return n;
        n = fetchNodeFromDB(hash);
        if (n) dbLookupsCount++;
        if (level < 16 && n) midCache.put(hash, n);
        return n;
    }

    void generateProof(Node *node, vector<string> &proof, const string &target, int level = 0) {
        if (!node || (!node->left && !node->right)) return;
        string targetHash = hash_func(target);
        Node *left = getNode(node->left->hash, level + 1);
        Node *right = getNode(node->right->hash, level + 1);
        if (targetHash < left->hash) {
            proof.push_back(right ? right->hash : hash_func(""));
            generateProof(left, proof, target, level + 1);
        } else {
            proof.push_back(left ? left->hash : hash_func(""));
            generateProof(right, proof, target, level + 1);
        }
    }

    vector<string> getProof(const string &target) {
        vector<string> proof;
        if (root) generateProof(root.get(), proof, target);
        return proof;
    }

    string getRoot() const { return root ? root->hash : hash_func(""); }
    size_t midCacheCount() const { return midCache.size(); }
    size_t pinnedCount() const { return pinnedNodes.size(); }
};

// --------------------------- Main Benchmark ---------------------------
int main(int argc, char *argv[]) {
    openDB();
    execSQL("DROP TABLE IF EXISTS nodes;");
    execSQL("CREATE TABLE nodes(hash TEXT PRIMARY KEY, left_hash TEXT, right_hash TEXT, data TEXT);");

    int N;
    if (argc > 1) N = stoi(argv[1]);
    int cache = 100;
    if(argc > 2) cache = stoi(argv[2]);

    vector<string> leaves;
    for (int i = 0; i < N; i++) leaves.push_back("tx" + to_string(i));

    // --- AVL CSMT ---
    CSMT_AVL csmt(cache);
    auto start = chrono::high_resolution_clock::now();
    csmt.buildTree(leaves);
    auto end = chrono::high_resolution_clock::now();
    cout << " RBTree CSMT build time: "
         << chrono::duration_cast<chrono::milliseconds>(end - start).count() << " ms\n";

    auto proofStart = chrono::high_resolution_clock::now();
    for (auto &tx : leaves) csmt.getProof(tx);
    auto proofEnd = chrono::high_resolution_clock::now();
    cout << "RB Tree Cache CSMT total proof generation time for " << N << " proofs: "
         << chrono::duration_cast<chrono::milliseconds>(proofEnd - proofStart).count() << " ms\n";
    cout << "RB Tree Cache Root hash: " << csmt.getRoot() << "\n";
    cout<<"dblookup: "<<csmt.dbLookupsCount++;
   closeDB();
}