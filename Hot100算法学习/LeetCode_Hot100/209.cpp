#include <iostream>
#include <vector>
#include <unordered_map>

/**给定一个含有 n 个正整数的数组和一个正整数 target 。

找出该数组中满足其总和大于等于 target 的长度最小的
子数组 [numsl, numsl+1, ..., numsr-1, numsr]，
并返回其长度。如果不存在符合条件的子数组，返回 0 。



示例 1：
输入：target = 7, nums = [2,3,1,2,4,3]
输出：2
解释：子数组 [4,3] 是该条件下的长度最小的子数组

示例 2：
输入：target = 4, nums = [1,4,4]
输出：1

示例 3：
输入：target = 11, nums = [1,1,1,1,1,1,1,1]
输出：0


1 <= target <= 10^9
1 <= nums.length <= 10^5
1 <= nums[i] <= 10^4
*/

using namespace std;
class Solution
{
public:
    static int minSubArrayLen(int target, vector<int> &nums)
    {
        int l = 0;
        int r = 0;
        int res = nums.size() + 1;
        int windowSum = 0;
        while (l < nums.size())
        {
            // r++; // windowSum一定是单调递增的
            windowSum += nums[r];
            if (windowSum > target)
            {
                windowSum -= nums[l]; // 扣掉l端点的值
                l++;
            }
            if (windowSum == target)
                res = ((r - l + 1) > res) ? res : (r - l + 1);
            r++;
        }
        return (res == nums.size() + 1) ? 0 : res;
    }
};

int main(int argc, char const *argv[])
{
    vector<int> nums = {2, 3, 1, 2, 4, 3};
    int target = 7;
    int res;
    res = Solution::minSubArrayLen(target, nums);
    cout << res << endl;
    return 0;
}
