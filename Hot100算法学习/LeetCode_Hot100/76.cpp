/*
给定两个字符串 s 和 t，长度分别是 m 和 n，返回 s 中的 最短窗口 子串，
使得该子串包含 t 中的每一个字符（包括重复字符）。如果没有这样的子串，返回空字符串 ""。

测试用例保证答案唯一。




示例 2：
输入：s = "a", t = "a"
输出："a"
解释：整个字符串 s 是最小覆盖子串。

示例 3:
输入: s = "a", t = "aa"
输出: ""
解释: t 中两个字符 'a' 均应包含在 s 的子串中，
因此没有符合条件的子字符串，返回空字符串。


示例 1：
输入：s = "ADOBECODEBANC", t = "ABC"
输出："BANC"
解释：最小覆盖子串 "BANC" 包含来自字符串 t 的 'A'、'B' 和 'C'。
 */

/***
1. 用 哈希表统计 t 中每个字符的出现次数
2. 初始化 left = 0, right = 0, count = 0
3. right 不断右移：
    如果 s[right] 是 t 中的字符，更新 window，如果该字符数量刚好满足需求，count++
    当 count == need.size() 时，尝试收缩窗口
4. left 不断右移收缩窗口：
    如果 s[left] 是 t 中的字符，更新 window，如果该字符数量不够了，count--
    更新最小窗口的起始位置和长度
重复 3-4 直到 right 遍历完 s
 */
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>
using namespace std;
class Solution
{
public:
    static string minWindow(string s, string t)
    {
        /*暴力法

        string res;
        string tmpres;
        int len = s.size() + 1;
        int cnt = 0;
        unordered_map<char, int> t_mp, s_mp;
        if (s.size() < t.size())
            return res;
        for (auto i : t)
            t_mp[i]++;
        for (int i = 0; i < s.size(); i++)
        {
            s_mp = t_mp;
            for (int j = i; j < s.size(); j++)
            {
                tmpres.push_back(s[j]);
                cnt++;
                if (t.find(s[j]) != string::npos) // 含有的话，就加一
                    s_mp[s[j]]--;                 // 只要判断是否所有的都<=0就行了
                bool allNonPositive = true;       // 手动判断是否全部包含
                for (const auto &kv : s_mp)
                {
                    if (kv.second > 0)
                    {
                        allNonPositive = false;
                        break;
                    }
                }
                if (allNonPositive) // 包含
                {
                    if (cnt < len)
                    {
                        res = tmpres;
                        len = res.size();
                    }
                    break; // 包含了就别再往后找了
                }
            }
            tmpres.clear();
            cnt = 0;
        }
        return res;
*/

        /*滑动窗口+哈希
        int r = 0;
        int l = 0;
        int cnt = 0;
        unordered_map<char, int> t_mp, s_mp; // char表示某个字符，int表示字符出现的个数
        // vector<int> mp(52, 0);
        for (int i = 0; i < t.size(); i++)
            // mp[t[i] - 'A']++; // 小写码值比大写码值要大
            mp[t[i]]++; // 最好别用数组模拟，大小写差了32
        string res;
        while (r < s.size())
        {
            if (t.find(s[r]) != NULL) // 找到了
            {

                cnt++;
                r++;
            }
        }
            */
    }
};
int main(int argc, char const *argv[])
{
    string s = "ADOBECODEBANC";
    string t = "ABC";
    string res;
    res = Solution::minWindow(s, t);
    cout << res << endl;
    return 0;
}
