#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
using namespace std;
/**
 * 定两个字符串 s 和 p，
 * 找到 s 中所有 p 的 异位词 的子串，
 * 返回这些子串的起始索引
 * 不考虑答案输出的顺序
字母异位词是通过重新排列不同单词或短语的字母而形成
的单词或短语，并使用所有原字母一次

示例 1:
输入: s = "cbaebabacd", p = "abc"
输出: [0,6]
解释:
起始索引等于 0 的子串是 "cba", 它是 "abc" 的异位词。
起始索引等于 6 的子串是 "bac", 它是 "abc" 的异位词。

示例 2:
输入: s = "abab", p = "ab"
输出: [0,1,2]
解释:
起始索引等于 0 的子串是 "ab", 它是 "ab" 的异位词。
起始索引等于 1 的子串是 "ba", 它是 "ab" 的异位词。
起始索引等于 2 的子串是 "ab", 它是 "ab" 的异位词。

 */
class Solution
{
public:
    static vector<int> findAnagrams(string s, string p)
    {
        unordered_map<char, int> mymap;
        vector<int> res;
        int i = 0;
        for (int u = 0; u < p.size(); u++)
            mymap.insert(p[u]); // 先全部加入set中
        while (i < s.size())
        {
            char c = s[i];
            if (mymap.find(c) != mymap.end()) // 找到
            {
                ;
            }

            i++;
        }
        // vector<int> res;
        // int relen = 0;
        // int mySet[26]; // 题目只有小写字母
        // for (int i = 0; i < p.size(); i++)
        //     mySet[p[i] - 'a']++;
        // for (int j = 0; j < s.size(); j++)
        // {
        //     for (int k = 0; k < p.size(); k++)
        //         mySet[s[k] - 'a']--;
        //     for (int l = 0; l < 26; l++)
        //         if (mySet[l] != 0)
        //             break;
        //     res.push_back(j);
        // }
        // return res;
    }
};
int main(int argc, char const *argv[])
{
    string s = "cbaebabacd";
    string p = "abc";
    vector<int> res;
    res = Solution::findAnagrams(s, p);
    for (int i = 0; i < res.size(); i++)
        cout << res[i] << " ";
    return 0;
}
