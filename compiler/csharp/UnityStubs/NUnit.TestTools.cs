// What a Unity test names of NUnit and of Unity's Test Framework (com.unity.test-framework), with their signatures, as
// far as the developer pages' tests use them (docs/pages/testing.md), so that those examples compile outside Unity
// (`node tools/docs.mjs --check-unity`). Nothing here runs a test.

using System;

namespace NUnit.Framework
{
    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class TestAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class SetUpAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class TearDownAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class OneTimeSetUpAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class OneTimeTearDownAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Class, AllowMultiple = true, Inherited = true)]
    public class TestFixtureAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Class | AttributeTargets.Method, AllowMultiple = false, Inherited = true)]
    public class TimeoutAttribute : Attribute { public TimeoutAttribute(int timeout) { } }

    public class Assert
    {
        public static void IsTrue(bool condition) { }
        public static void IsTrue(bool condition, string message, params object[] args) { }
        public static void IsFalse(bool condition) { }
        public static void IsFalse(bool condition, string message, params object[] args) { }
        public static void IsNull(object anObject) { }
        public static void IsNull(object anObject, string message, params object[] args) { }
        public static void IsNotNull(object anObject) { }
        public static void IsNotNull(object anObject, string message, params object[] args) { }
        public static void AreEqual(object expected, object actual) { }
        public static void AreEqual(object expected, object actual, string message, params object[] args) { }
        public static void AreEqual(double expected, double actual, double delta) { }
        public static void AreEqual(double expected, double actual, double delta, string message, params object[] args) { }
        public static void AreNotEqual(object expected, object actual) { }
        public static void AreNotEqual(object expected, object actual, string message, params object[] args) { }
        public static void Greater(int arg1, int arg2) { }
        public static void Greater(int arg1, int arg2, string message, params object[] args) { }
        public static void Greater(uint arg1, uint arg2) { }
        public static void Greater(uint arg1, uint arg2, string message, params object[] args) { }
        public static void Greater(long arg1, long arg2) { }
        public static void Greater(long arg1, long arg2, string message, params object[] args) { }
        public static void Greater(float arg1, float arg2) { }
        public static void Greater(float arg1, float arg2, string message, params object[] args) { }
        public static void Greater(double arg1, double arg2) { }
        public static void Greater(double arg1, double arg2, string message, params object[] args) { }
        public static void Less(int arg1, int arg2) { }
        public static void Less(int arg1, int arg2, string message, params object[] args) { }
        public static void Less(uint arg1, uint arg2) { }
        public static void Less(uint arg1, uint arg2, string message, params object[] args) { }
        public static void Less(long arg1, long arg2) { }
        public static void Less(long arg1, long arg2, string message, params object[] args) { }
        public static void Less(float arg1, float arg2) { }
        public static void Less(float arg1, float arg2, string message, params object[] args) { }
        public static void Less(double arg1, double arg2) { }
        public static void Less(double arg1, double arg2, string message, params object[] args) { }
        public static void GreaterOrEqual(int arg1, int arg2) { }
        public static void GreaterOrEqual(int arg1, int arg2, string message, params object[] args) { }
        public static void GreaterOrEqual(float arg1, float arg2) { }
        public static void GreaterOrEqual(float arg1, float arg2, string message, params object[] args) { }
        public static void GreaterOrEqual(double arg1, double arg2) { }
        public static void GreaterOrEqual(double arg1, double arg2, string message, params object[] args) { }
        public static void LessOrEqual(int arg1, int arg2) { }
        public static void LessOrEqual(int arg1, int arg2, string message, params object[] args) { }
        public static void LessOrEqual(float arg1, float arg2) { }
        public static void LessOrEqual(float arg1, float arg2, string message, params object[] args) { }
        public static void LessOrEqual(double arg1, double arg2) { }
        public static void LessOrEqual(double arg1, double arg2, string message, params object[] args) { }
        public static void Fail() { }
        public static void Fail(string message, params object[] args) { }
        public static void Pass() { }
        public static void Pass(string message, params object[] args) { }
    }
}

namespace UnityEngine.TestTools
{
    // A test that runs over frames: its method returns an IEnumerator, as a coroutine does
    [AttributeUsage(AttributeTargets.Method)]
    public class UnityTestAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public class UnitySetUpAttribute : Attribute { }

    [AttributeUsage(AttributeTargets.Method)]
    public class UnityTearDownAttribute : Attribute { }
}
