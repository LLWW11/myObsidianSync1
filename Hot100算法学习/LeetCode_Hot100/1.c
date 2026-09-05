/**给定一个整数数组 nums 和一个整数目标值 target，
 * 请你在该数组中找出和为目标值 target的那 两个 整数，并返回它们的数组下标。
你可以假设每种输入只会对应一个答案，并且你不能使用两次相同的元素。
你可以按任意顺序返回答案。


示例 1：
输入：nums = [2,7,11,15], target = 9
输出：[0,1]
解释：因为 nums[0] + nums[1] == 9 ，返回 [0, 1] 。

示例 2：
输入：nums = [3,2,4], target = 6
输出：[1,2]

示例 3：
输入：nums = [3,3], target = 6
输出：[0,1]
 *
 */

#include <stdio.h>
#include <stdbool.h>
#include <string.h>

int *twoSum(int *nums, int numsSize, int target, int *returnSize)
{
    int hashMap[numsSize];
    int *res;
    res = (int *)malloc(2 * sizeof(int));
    memcpy(nums, hashMap, numsSize);
    for (int i = 0; i < numsSize; i++)
        if (target - nums[i])
}

int main(int argc, char const *argv[])
{
    int nums[] = {2, 7, 11, 15};
    int target = 9;
    int returnSize = 2;
    int numSize = sizeof(nums) / sizeof(int);
    return 0;
}
//
//  核心逻辑：
//  在单层遍历当前元素 x 的同时，
//  查验 target - x 是否已经存在于哈希表中；
//  存在直接返回，若不存在则将 x 存入哈希表。
