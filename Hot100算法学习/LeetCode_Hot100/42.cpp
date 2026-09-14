/**
给定 n 个非负整数表示每个宽度为 1 的柱子的高度图，
计算按此排列的柱子，下雨之后能接多少雨水。



示例 1：
输入：height = [2,0,1,0,2,1,0,1,3,2,1,2,1]
输出：6

3 |                         #
2 | #  ~  ~  ~  #  ~  ~  ~  #  #  ~  #
1 | #  ~  #  ~  #  #  ~  #  #  #  #  #  #
  +------------------------------------------
    0  1  2  3  4  5  6  7  8  9  10 11 12
解释：上面是由数组 [2,0,1,0,2,1,0,1,3,2,1,2,1] 表示的高度图，
在这种情况下，可以接 10 个单位的雨水。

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


 *
 */
#include <iostream>
#include <string>
#include <vector>
#include <unordered_map>
using namespace std;
class Solution
{
public:
    static int trap(vector<int> &height)
    {
        int rain = 0;
        int fast = 0;
        int slow = 0;
        while (fast < height.size())
        {
            // 先从第一个非零的高度开始
            while (height[slow] == 0 || height[fast] == 0)
            {
                if (height[slow] == 0)
                    slow++;
                if (height[fast] == 0)
                    fast++;
            }

            while (height[slow] > height[fast])
            {
                if (height[slow] == 0)
                    slow++;
                if (height[slow] > height[fast])
                    fast++;
            }
            slow = fast;
            fast++;
        }
        return rain;
    }
};
/*
输入：height = [2,0,1,0,2,1,0,1,3,2,1,2,1]
输出：6

3 |                            #
2 |    #  ~  ~  ~  #  ~  ~  ~  #  #  ~  #
1 |    #  ~  #  ~  #  #  ~  #  #  #  #  #  #
  +------------------------------------------
    0  1  2  3  4  5  6  7  8  9  10 11 12
解释：上面是由数组 [0,2,0,1,0,2,1,0,1,3,2,1,2,1] 表示的高度图，
在这种情况下，可以接 10 个单位的雨水。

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


 *
 */
int main(int argc, char const *argv[])
{

    vector<int> heigh = {4, 2, 0, 3, 2, 5, 2, 5};
    int res;
    res = Solution::trap(heigh);
    cout << res << endl;
    return 0;
}
