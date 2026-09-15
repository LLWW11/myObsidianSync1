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
        /* map版滑动窗口*/
        unordered_map<char, int> mymap;
        vector<int> res;
        int i = 0;
        if (s.size() < p.size())
            return res;
        for (int u = 0; u < p.size(); u++)
            mymap.insert({p[u], u}); // 先全部加入 map 中
        while (i < s.size())
        {
            char c = s[i];
            if (mymap.find(c) != mymap.end()) // 找到
            {
                ;
            }
            i++;
        }

        /*暴力解法
        vector<int> res;
        vector<int> p_Set(26, 0); // 题目只有小写字母
        vector<int> s_Set(26, 0);
        if (s.size() < p.size())
            return res;
        for (int i = 0; i < p.size(); i++)
            p_Set[p[i] - 'a']++; // p_Set不变
        for (int j = 0; j <= s.size() - p.size(); j++)
        {
            s_Set.assign(26, 0);
            for (int i = 0; i < p.size(); i++)
                s_Set[s[j + i] - 'a']++;
            if (s_Set == p_Set)
                res.push_back(j);
        }
        return res;

        */

        /*滑动窗口vector版本

        vector<int> s_Set(26, 0);
        vector<int> p_Set(26, 0);
        vector<int> res;
        int r = 0;
        int l = 0;
        if (s.size() < p.size())
            return res;
        for (int u = 0; u < p.size(); u++)
            p_Set[p[u] - 'a']++; // p_Set不变了
        while (r < s.size())
        {
            s_Set[s[r] - 'a']++; // 窗口右边界一个一个纳入元素
            if ((r - l + 1) > p.size())
            {
                s_Set[s[l] - 'a']--;
                l++;
            }
            if ((r - l + 1) == p.size())
            {
                if (p_Set == s_Set)
                    res.push_back(l);
            }
            r++;
        }
        return res;
         */
    }
};
int main(int argc, char const *argv[])
{
    string s = "ecbaebabacd";
    string p = "abc";
    // string s = "abab";
    // string p = "ab";
    vector<int> res;
    res = Solution::findAnagrams(s, p);
    for (int i = 0; i < res.size(); i++)
        cout << res[i] << " ";
    return 0;
}
