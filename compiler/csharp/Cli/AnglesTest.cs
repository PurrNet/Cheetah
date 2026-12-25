// The angles Unity's side makes of a camera's rotation and of a ray's direction (ScreenSampling.Angles), which the
// player's input sends in place of vectors: turned back into a rotation, as the simulation turns them
// (`quaternion.Euler`), they are the rotation they were made of.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using Math = System.Math;

static class AnglesTest
{
    const double Degree = Math.PI / 180;

    public static List<string> Problems()
    {
        var problems = new List<string>();
        void near(string what, double got, double wanted, double by)
        {
            if (!(Math.Abs(got - wanted) <= by) && problems.Count < 20)
                problems.Add($"{what}: {got:R}, expected {wanted:R}");
        }

        foreach (double pitch in new[] { 0, 0.01, 30, 60, 89, 89.9, 89.99, 90, -0.01, -45, -89.9, -90 })
            foreach (double yaw in new[] { 0, 0.5, 45, 90, 179.9, 180, 270, 359.5 })
                foreach (double roll in new[] { 0, 12, 90, 180, 355 })
                {
                    string at = $"({pitch}, {yaw}, {roll})";
                    var turn = Euler(pitch, yaw, roll);
                    var made = new Quaternion { x = (float)turn.x, y = (float)turn.y, z = (float)turn.z, w = (float)turn.w };
                    var angles = ScreenSampling.Angles(made);
                    if (angles.x < 0 || angles.x >= 360 || angles.y < 0 || angles.y >= 360 || angles.z < 0 || angles.z >= 360)
                        problems.Add($"{at}: ({angles.x}, {angles.y}, {angles.z}) isn't within 0 to 360");
                    if (roll == 0 && Math.Abs(pitch) < 89.95 && angles.z != 0)
                        problems.Add($"{at}: a roll of {angles.z:R} where there is none");
                    var back = Euler(angles.x, angles.y, angles.z);
                    // The same rotation as q or -q, to a float's rounding (1e-5 straight up and down, where Angles says why)
                    double same = Math.Abs(back.x * made.x + back.y * made.y + back.z * made.z + back.w * made.w);
                    double size = Math.Sqrt((double)made.x * made.x + (double)made.y * made.y + (double)made.z * made.z + (double)made.w * made.w);
                    near($"{at}: how alike the rotation made again is", same / size, 1, 1e-10);

                    // The same of the way it looks, which a roll doesn't turn
                    double level = Math.Cos(pitch * Degree);
                    double x = Math.Sin(yaw * Degree) * level, y = -Math.Sin(pitch * Degree), z = Math.Cos(yaw * Degree) * level;
                    var way = ScreenSampling.Angles(new Vector3 { x = (float)(x * 3), y = (float)(y * 3), z = (float)(z * 3) });
                    double flat = Math.Cos(way.x * Degree);
                    near($"{at}: the direction's x", Math.Sin(way.y * Degree) * flat, x, 1e-6);
                    near($"{at}: the direction's y", -Math.Sin(way.x * Degree), y, 1e-6);
                    near($"{at}: the direction's z", Math.Cos(way.y * Degree) * flat, z, 1e-6);
                }
        var none = ScreenSampling.Angles(default(Quaternion));
        if (none.x != 0 || none.y != 0 || none.z != 0)
            problems.Add("no rotation at all is no angles");
        return problems;
    }

    // Unity's Quaternion.Euler: about z, then x, then y
    static (double x, double y, double z, double w) Euler(double pitch, double yaw, double roll)
    {
        double sx = Math.Sin(pitch * Degree / 2), cx = Math.Cos(pitch * Degree / 2), sy = Math.Sin(yaw * Degree / 2), cy = Math.Cos(yaw * Degree / 2),
            sz = Math.Sin(roll * Degree / 2), cz = Math.Cos(roll * Degree / 2);
        return (cy * sx * cz + sy * cx * sz, sy * cx * cz - cy * sx * sz, cy * cx * sz - sy * sx * cz, cy * cx * cz + sy * sx * sz);
    }
}
