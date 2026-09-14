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
        int currLen = 1;
        int maxLen = 0;
        int fast = 0;
        int slow = 0;
        unordered_map<int, char> mymap;
        mymap.clear();
        while (fast < s.size() - 1)
        {
            if (mymap.find(s[fast]) == mymap.end())
            {
                currLen++;
                mymap.insert({fast, s[fast]});
            }
            else
            {
                maxLen = (maxLen > currLen) ? maxLen : currLen;
                currLen = 1;
                slow = (mymap.find(s[fast]))->second + 1;
                mymap.clear();
            }
            fast++;
        }
        return maxLen;
    }
};

int main(int argc, char const *argv[])
{
    string s = "pwAsqwkew";
    // string s = "abcabcbb";
    int maxLen = -1;
    maxLen = Solution::lengthOfLongestSubstring(s);
    cout << maxLen << endl;
    return 0;
}
