using UnityEngine;
using UnityEngine.EventSystems;
using UnityEngine.UI;

namespace LastShelter
{
    public class GameBootstrap : MonoBehaviour
    {
        void Awake()
        {
            Application.targetFrameRate = 60;
            Screen.sleepTimeout = SleepTimeout.NeverSleep;
            if (FindObjectOfType<GameManager>() == null)
                new GameObject("GameManager").AddComponent<GameManager>();
            if (FindObjectOfType<WorldBuilder>() == null)
                new GameObject("WorldBuilder").AddComponent<WorldBuilder>();
            if (FindObjectOfType<HUDController>() == null)
                new GameObject("HUD").AddComponent<HUDController>();
        }
    }
}
