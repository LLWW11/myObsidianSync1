/**
 * 给定一个数组 nums，编写一个函数将所有 0 移动到数组的末尾，同时保持非零元素的相对顺序。
请注意 ，必须在不复制数组的情况下原地对数组进行操作。



示例 1:
输入: nums = [2,0,1,0,3,12,3,0]
输出: [2,1,3,12,3,0,0,0]

示例 2:
输入: nums = [0]
输出: [0]
 */

#include <iostream>
#include <vector>

using namespace std;
class Solution
{
public:
    static void moveZeroes(vector<int> &nums)
    {
        int fast = 0;
        int slow = 0;
        for (fast = 0; fast < nums.size(); fast++)
        {
            if (nums[fast] != 0)
                nums[slow++] = nums[fast];
        }
        while (slow < nums.size())
            nums[slow++] = 0;
    }
};
int main(int argc, char const *argv[])
{
    vector<int> nums = {2, 0, 0, 1, 0, 3, 12, 3, 0};
    Solution::moveZeroes(nums);
    for (auto i : nums)
        cout << i << " ";
    return 0;
}
