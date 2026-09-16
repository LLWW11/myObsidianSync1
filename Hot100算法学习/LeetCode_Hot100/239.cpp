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

        /* 双端队列
        在单调队列中，deque 建议保存元素的下标：
        维持单调性：每次新加入元素时，从队尾弹出所有小于等于当前值的元素
        （因为它们不可能再成为后续窗口的最大值）。
        判断过期：队首下标如果已经不在当前窗口范围
        （dq.front() <= i - k），从队头弹出。
        此时队头元素对应的数值永远是当前窗口的最大值。 */

        vector<int> res;
        deque<int> dq;
        for (int i = 0; i < nums.size(); i++)
        {
            while (!dq.empty() && dq.front() <= i - k)
                dq.pop_front();
            while (!dq.empty() && nums[dq.back()] <= nums[i])
                dq.pop_back();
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
