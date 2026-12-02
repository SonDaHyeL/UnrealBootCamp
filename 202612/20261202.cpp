
#include <iostream>
#include <vector>
#include <list>
#include <string>

using namespace std;

template <typename V>
class HashTable
{
    vector<list<V>> table;

    size_t hashFunction(const string& key) const
    {
        size_t hash = 0;

        for (char c : key)
            hash = hash * 31 + c;

        return hash % table.size();
    }

public:
    HashTable(size_t size = 101)
        : table(size == 0 ? 101 : size) {
    }

    void insert(const string& key, const V& value)
    {
        size_t idx = hashFunction(key);

        for (auto& v : table[idx])
        {
            if (v.getKey() == key)
            {
                v = value;
                return;
            }
        }

        table[idx].push_back(value);
    }

    bool find(const string& key, V& value)
    {
        size_t idx = hashFunction(key);

        for (auto& v : table[idx])
        {
            if (v.getKey() == key)
            {
                value = v;
                return true;
            }
        }

        return false;
    }

    void erase(const string& key)
    {
        size_t idx = hashFunction(key);

        for (auto it = table[idx].begin();
            it != table[idx].end(); ++it)
        {
            if (it->getKey() == key)
            {
                table[idx].erase(it);
                return;
            }
        }
    }
};

class Student
{
    string key;
    int score;

public:
    Student(string k, int s) : key(k), score(s) {}

    string getKey() const
    {
        return key;
    }
};


int main()
{
    HashTable<Student> ht;

    ht.insert("A001", Student("A001", 90));
    ht.insert("A002", Student("A002", 85));

    Student s("", 0);

    if (ht.find("A001", s))
        cout << s.getKey() << endl;

    ht.erase("A002");

    return 0;
}