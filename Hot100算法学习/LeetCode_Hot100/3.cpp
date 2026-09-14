/**
 * 给定一个字符串 s，
 * 请你找出其中不含有重复字符的 最长 子串 的长度。
 *
示例 1:
输入: s = "abcabcbb"
输出: 3
解释: 因为无重复字符的最长子串是 "abc"，所以其长度为 3。注意 "bca" 和 "cab" 也是正确答案。

示例 2:
输入: s = "bbbbb"
输出: 1
解释: 因为无重复字符的最长子串是 "b"，所以其长度为 1。

示例 3:
输入: s = "pwwkew"
输出: 3
解释: 因为无重复字符的最长子串是 "wke"，所以其长度为 3。
     请注意，你的答案必须是 子串 的长度，"pwke" 是一个子序列，不是子串。
 */

#include <iostream>
#include <string>
#include <unordered_set>
#include <unordered_map>
using namespace std;

class Solution
{
public:
    static int lengthOfLongestSubstring(string s)
    {
        unordered_map<char, int> mymap;
        int maxLen = 0;
        int fast = 0;
        int slow = 0;
        int currLen = 0;
        if (s.size() == 0 || s.size() == 1)
            return s.size();
        while (fast < s.size())
        {
            char c = s[fast];
            if (mymap.find(c) != mymap.end() && mymap[c] >= slow) // 找到且找到的这个位置比当前slow靠后
            {
                slow = (mymap.find(c))->second + 1;
            }
            currLen = fast - slow + 1;
            mymap[c] = fast;
            maxLen = (maxLen > currLen) ? maxLen : currLen;
            fast++;
        }
        return maxLen;
    }
};

int main(int argc, char const *argv[])
{
    // string s = "ccbbcc";
    // string s = "abcabcbb";
    // string s = "AqswRqawBA";
    string s = "mqabc";

    int maxLen = -1;
    maxLen = Solution::lengthOfLongestSubstring(s);
    cout << maxLen << endl;
    return 0;
}
