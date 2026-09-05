/**
 * 给定两个字符串 s 和 t ，编写一个函数来判断 t 是否是 s 的 字母异位词。
示例 1:
输入: s = "anagram", t = "nagaram"
输出: true

示例 2:
输入: s = "rat", t = "car"
输出: false
 */
#include <iostream>
#include <string>
using namespace std;
class Solution
{
public:
    static bool isAnagram(string s, string t)
    {
        if (s.size() != t.size())
            return false;
        int HashMap[26] = {0};
        for (int i = 0; i < s.size(); i++)
        {
            HashMap[s.at(i) - 'a']++;
            HashMap[t.at(i) - 'a']--;
        }
        for (int j = 0; j < 26; j++)
        {
            if (HashMap[j] != 0)
                return false;
        }
        return true;
    }
};

int main(int argc, char const *argv[])
{
    std::string s = "Hello, world!";
    std::string t = "Heworldllo, !";
    bool res = Solution::isAnagram(s, t);
    cout << boolalpha;
    cout << Solution::isAnagram(s, t) << endl; // true
    return 0;
}
