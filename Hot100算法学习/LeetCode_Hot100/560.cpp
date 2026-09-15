/**
 * 给你一个整数数组 nums 和一个整数 k ，
 * 请你统计并返回 该数组中和为 k 的子数组的个数 。
 * 子数组是数组中元素的连续非空序列。



示例 1：
输入：nums = [1,1,1], k = 2
输出：2

示例 2：
输入：nums = [1,2,3], k = 3
输出：2

 */
#include <iostream>
#include <vector>
#include <unordered_map>
using namespace std;
class Solution
{
public:
    static int subarraySum(vector<int> &nums, int k)
    {
        /*暴力解法：超时
        int cnt = 0;
        int i = 0;
        for (i = 0; i < nums.size(); i++)
        {
            int sumTmp = 0;
            for (int j = i; j < nums.size(); j++)
            {
                sumTmp += nums[j];
                if (sumTmp == k)
                    cnt++;
            }
        }
        return cnt;
        */

        /*法二： */
        unordered_map<int, int> mp; //<前缀和, 出现次数>>
        mp[0] = 1;
        int preSum = 0;
        int cnt = 0;
        int l = 0, r = 0;
        for (r = 0; r < nums.size(); r++)
        {
            preSum += nums[r]; // 计算前r个的和
            if (mp.find(preSum - k) != mp.end())
                cnt += mp[preSum - k];
            mp[preSum]++; // 然后这个前r个的和的结果出现的次数++
        }
        return cnt;
    }
};

int main(int argc, char const *argv[])
{
    vector<int> nums = {6, 4, 3, 1};
    int k = 10;
    int res;
    res = Solution::subarraySum(nums, k);
    cout << res << endl;
    return 0;
}
