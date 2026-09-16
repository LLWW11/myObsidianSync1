/*
给定两个字符串 s 和 t，长度分别是 m 和 n，返回 s 中的 最短窗口 子串，
使得该子串包含 t 中的每一个字符（包括重复字符）。如果没有这样的子串，返回空字符串 ""。

测试用例保证答案唯一。



示例 1：
输入：s = "ADOBECODEBANC", t = "ABC"
输出："BANC"
解释：最小覆盖子串 "BANC" 包含来自字符串 t 的 'A'、'B' 和 'C'。

示例 2：
输入：s = "a", t = "a"
输出："a"
解释：整个字符串 s 是最小覆盖子串。

示例 3:
输入: s = "a", t = "aa"
输出: ""
解释: t 中两个字符 'a' 均应包含在 s 的子串中，
因此没有符合条件的子字符串，返回空字符串。
 */

/***
1. 用 need 哈希表统计 t 中每个字符的出现次数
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
using namespace std;
class Solution
{
public:
    string minWindow(string s, string t)
    {
        int r = 0;
        int l = 0;
        int cnt = 0;
        unordered_map<char, int> mp; //<char表示某个字符，int表示字符出现的个数
        string res;
        if (s.size() < t.size())
            return res;
        while (r < s.size())
        {
            ;
        }
    }
};
int main(int argc, char const *argv[])
{
    string s = "ADOBECODEBANC";
    string t = "ABC";
    return 0;
}
