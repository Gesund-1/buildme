using UnityEngine;

namespace LastShelter
{
    public class GameManager : MonoBehaviour
    {
        public static GameManager Instance { get; private set; }
        public PlayerStats PlayerStats { get; private set; }
        public Inventory Inventory { get; private set; }
        public bool IsGameOver { get; private set; }

        void Awake()
        {
            if (Instance != null && Instance != this) { Destroy(gameObject); return; }
            Instance = this;
            DontDestroyOnLoad(gameObject);
            PlayerStats = new PlayerStats();
            Inventory = new Inventory();
            Inventory.Add("wood", 5);
            Inventory.Add("stone", 3);
            Inventory.Add("food", 2);
            SaveSystem.Load(PlayerStats, Inventory);
        }

        public void GameOver()
        {
            IsGameOver = true;
            Time.timeScale = 0f;
        }

        public void Restart()
        {
            Time.timeScale = 1f;
            IsGameOver = false;
            UnityEngine.SceneManagement.SceneManager.LoadScene(0);
        }
    }
}
