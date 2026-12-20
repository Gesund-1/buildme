#if UNITY_EDITOR
using UnityEditor;
using UnityEditor.SceneManagement;
using UnityEditor.Build;
using UnityEngine;
using UnityEngine.SceneManagement;
using System.IO;

namespace LastShelter.EditorTools
{
    public static class BuildProject
    {
        [MenuItem("Last Shelter/Build Android APK")]
        public static void BuildAndroid()
        {
            EnsureScene();
            EditorUserBuildSettings.SwitchActiveBuildTarget(BuildTargetGroup.Android, BuildTarget.Android);
            PlayerSettings.SetApplicationIdentifier(NamedBuildTarget.Android, "com.gesund1.lastsheltersurvival");
            PlayerSettings.productName = "Last Shelter: Survival";
            PlayerSettings.bundleVersion = "0.1.0";
            PlayerSettings.Android.bundleVersionCode = 1;
            PlayerSettings.Android.targetArchitectures = AndroidArchitecture.ARM64;
            PlayerSettings.defaultInterfaceOrientation = UIOrientation.LandscapeLeft;
            var options = new BuildPlayerOptions {
                scenes = new[] { "Assets/_Project/Scenes/Bootstrap.unity" },
                locationPathName = "Builds/Last-Shelter-Survival.apk",
                target = BuildTarget.Android,
                options = BuildOptions.None
            };
            Directory.CreateDirectory("Builds");
            var report = BuildPipeline.BuildPlayer(options);
            if(report.summary.result != UnityEditor.Build.Reporting.BuildResult.Succeeded)
                throw new System.Exception("Android build failed: " + report.summary.result);
            Debug.Log("APK built: " + options.locationPathName);
        }

        public static void EnsureScene()
        {
            const string path = "Assets/_Project/Scenes/Bootstrap.unity";
            Directory.CreateDirectory("Assets/_Project/Scenes");
            if (!File.Exists(path))
            {
                var scene = EditorSceneManager.NewScene(NewSceneSetup.DefaultGameObjects, NewSceneMode.Single);
                new GameObject("GameBootstrap").AddComponent<LastShelter.GameBootstrap>();
                EditorSceneManager.SaveScene(scene, path);
            }
            EditorBuildSettings.scenes = new[] { new EditorBuildSettingsScene(path, true) };
        }
    }
}
#endif
