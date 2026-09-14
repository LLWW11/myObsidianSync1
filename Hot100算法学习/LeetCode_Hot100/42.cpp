/**
给定 n 个非负整数表示每个宽度为 1 的柱子的高度图，
计算按此排列的柱子，下雨之后能接多少雨水。

 */
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
using namespace std;
/*
示例 1
输入：height = [0,4,0,1,0,2,1,0,1,3,2,1,2,1]
输出：6
4 |    #
3 |    #  ~  ~  ~  ~  ~  ~  ~  #
2 |    #  ~  ~  ~  #  ~  ~  ~  #  #  ~  #
1 |    #  ~  #  ~  #  #  ~  #  #  #  #  #  #
  +------------------------------------------
    0  1  2  3  4  5  6  7  8  9  10 11 12
解释：上面是由数组 [0,4,0,1,0,2,1,0,1,3,2,1,2,1] 表示的高度图，
在这种情况下，可以接 17 个单位的雨水。
*/

/*
示例 2：
输入：height = [4,2,0,3,2,5,2,5]
输出：12
5 |                #  ~  #
4 | #  ~  ~  ~  ~  #  ~  #
3 | #  ~  ~  #  ~  #  ~  #
2 | #  #  ~  #  #  #  #  #
1 | #  #  ~  #  #  #  #  #
  +------------------------
    0  1  2  3  4  5  6  7
 # 是柱子，~ 是接住的雨水
 */
class Solution
{
public:
    static int trap(vector<int> &height)
    {
        int rain = 0;
        int right = height.size() - 1;
        int left = 0;
        int leftMax = 0;
        int rightMax = 0;
        while (left < right)
        {
            if (height[left] < height[right])
            {
                leftMax = (leftMax > height[left]) ? leftMax : height[left];
                rain += leftMax - height[left];
                left++;
            }
            else
            {
                rightMax = (rightMax > height[right]) ? rightMax : height[right];
                rain += rightMax - height[right];
                right--;
            }
        }
        return rain;
    }
};

int main(int argc, char const *argv[])
{

    vector<int> heigh = {0, 4, 0, 1, 0, 2, 1, 0, 1, 3, 2, 1, 2, 1};
    int res;
    res = Solution::trap(heigh);
    cout << res << endl;
    return 0;
}
