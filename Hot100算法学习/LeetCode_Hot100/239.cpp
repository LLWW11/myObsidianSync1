/**
给你一个整数数组 nums，有一个大小为 k 的滑动窗口从数组的最左侧移动到数组的最右侧。
你只可以看到在滑动窗口内的 k 个数字。滑动窗口每次只向右移动一位。
返回 滑动窗口中的最大值 。


示例 1：
输入：nums = [1,3,-1,-3,5,3,6,7], k = 3
输出：[3,3,5,5,6,7]
解释：
滑动窗口的位置                最大值
---------------               -----
[1  3  -1] -3  5  3  6  7       3
 1 [3  -1  -3] 5  3  6  7       3
 1  3 [-1  -3  5] 3  6  7       5
 1  3  -1 [-3  5  3] 6  7       5
 1  3  -1  -3 [5  3  6] 7       6
 1  3  -1  -3  5 [3  6  7]      7


示例 2：
输入：nums = [1], k = 1
输出：[1]


 */
#include <iostream>
#include <vector>
#include <queue>
using namespace std;
class Solution
{
public:
    static vector<int> maxSlidingWindow(vector<int> &nums, int k)
    {
        /*直接法：超时
        vector<int> res(nums.size() - k + 1, 0);
        for (int i = 0; i < res.size(); i++)
        {
            int max = nums[i];
            for (int j = 0; j < k; j++)
                max = (max > nums[i + j]) ? max : nums[i + j];
            res[i] = max;
        }
        return res;
        */

        /* 双端队列 */
        vector<int> res(nums.size() - k + 1, 0);
        deque<int> dq;
        int max = nums[0];
        int j = 0;
        for (int i = 0; i < nums.size(); i++)
        {
            while (i < k)
            {
                dq.push_back(nums[i]);
                max = (nums[i] > max) ? nums[i] : max;
                i++; // 先排个队列再说
            }
            res[j++] = max;
            dq.push_back(nums[i]);
            dq.pop_front();
            max = (nums[i] > max) ? nums[i] : max;
        }
        return res;
    }
};
int main(int argc, char const *argv[])
{
    vector<int> nums = {1, 3, -1, -3, 5, 3, 6, 7};
    int k = 3;
    vector<int> res;
    res = Solution::maxSlidingWindow(nums, k);
    for (auto x : res)
        cout << x << " ";
    return 0;
}
