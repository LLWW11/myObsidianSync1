/**
 * 给定两个数组nums1和nums2,返回它们的交集。
 * 输出结果中的每个元素一定是唯一的。
 * 我们可以不考虑输出结果的顺序。
示例1：
输入：nums1=[1,2,2,1],nums2=[2,2]
输出：[2]

示例2：
输入：nums1 =[4,9,5]，nums2=[9,4,9,8,4]
输出：[9,4]
解释：[4,9]也是可通过的


提示：
1 <= nums1.length, nums2.length <= 1000
0 <= nums1[i], nums2[i] <= 1000
 */
#include <iostream>
#include <string>
#include <vector>
#include <unordered_set>
using namespace std;
class Solution
{
public:
    /*
        static vector<int> intersection(vector<int> &nums1, vector<int> &nums2)
        {
            vector<int> hashTable1(1001, 0);
            vector<int> res;
            for (int i = 0; i < nums1.size(); i++)
                hashTable1[nums1[i]] = 1; // 先标记nums1中出现了哪些数字
            for (int i = 0; i < nums2.size(); i++)
            {
                if (hashTable1[nums2[i]] == 1)
                    hashTable1[nums2[i]]++; // 在用另一种方法标记nums2中出现了哪些数
            } // 这样子直接返回hashTable的所有下标>1的数
            for (int i = 0; i < 1001; i++)
            {
                if (hashTable1[i] > 1)
                    res.push_back(i);
            }
            return res;
        }
            */
    static vector<int> intersection(vector<int> &nums1, vector<int> &nums2) {

    };
};

// class Solution
// {
//     ;
// }

int main(int argc, char const *argv[])
{
    /* code */
    vector<int> nums1 = {4, 9, 5, 9};
    vector<int> nums2 = {9, 4, 9, 8, 4};
    vector<int> res;
    res = Solution::intersection(nums2, nums1);
    for (int x : res)
        std::cout << x << ' ';

    return 0;
}
