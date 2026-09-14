/**给你一个字符串数组，请你将 字母异位词 组合在一起。
 * 可以按任意顺序返回结果列表。


示例 1:
输入: strs = ["eat", "tea", "tan", "ate", "nat", "bat"]
输出: [["bat"],["nat","tan"],["ate","eat","tea"]]

解释：
strs 中没有字符串可以通过重新排列来形成 "bat"。
字符串 "nat" 和 "tan" 是字母异位词，因为它们可以重新排列以形成彼此。
字符串 "ate" ，"eat" 和 "tea" 是字母异位词，因为它们可以重新排列以形成彼此。

示例 2:
输入: strs = [""]
输出: [[""]]

示例 3:
输入: strs = ["a"]
输出: [["a"]]
 *
 */
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
#include <algorithm>
using namespace std;
class Solution
{
public:
    /*暴力解法，力扣超时了

    static vector<vector<string>> groupAnagrams(vector<string> &strs)
    {
        unordered_map<string, int> mymap;
        vector<int> Sstr(26, 0);
        vector<vector<string>> res;
        vector<vector<int>> isUsed;
        for (int i = 0; i < strs.size(); i++)
        {
            vector<int> Pstr(26, 0);
            vector<string> tmp;
            for (int j = 0; j < strs[i].size(); j++)
                Pstr[strs[i][j] - 'a']++; //"eat"的哈希数组
            auto it = std::find(isUsed.begin(), isUsed.end(), Pstr);
            if (it != isUsed.end()) // 如果被用过就跳过
                continue;
            else
                isUsed.push_back(Pstr); // 如果没有就加入集合表示被用过

            for (int k = i; k < strs.size(); k++)
            {
                Sstr.assign(26, 0);
                for (int l = 0; l < strs[k].size(); l++)
                    Sstr[strs[k][l] - 'a']++; //"eat"的哈希数组 改

                if (Sstr == Pstr)
                    tmp.push_back(strs[k]);
            }
            res.push_back(tmp);
        }
        return res;
    }
     */

    /*    */

    static vector<vector<string>> groupAnagrams(vector<string> &strs)
    {

        unordered_map<string, vector<string>> mymap;
        vector<vector<string>> res;
        for (auto s : strs)
        {
            string key = s;
            std::sort(key.begin(), key.end());
            mymap[key].push_back(s);
        }
        for (auto &pair : mymap)
            res.push_back(pair.second);
        return res;
    }
};

int main(int argc, char const *argv[])
{
    /* code */
    vector<string> strs = {"eat", "tea", "tan", "ate", "nat", "bat"};
    vector<vector<string>> res;
    res = Solution::groupAnagrams(strs);
    for (const auto &row : res)
    {
        for (const auto &s : row)
        {
            cout << s << " ";
        }
        cout << '\n';
    }
    return 0;
}
