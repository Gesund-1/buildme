using UnityEngine;

namespace LastShelter
{
    [System.Serializable]
    public class PlayerStats
    {
        public float health = 100, hunger = 100, thirst = 100, stamina = 100, infection = 0;
        public void Tick(float dt)
        {
            hunger = Mathf.Max(0, hunger - dt * 0.12f);
            thirst = Mathf.Max(0, thirst - dt * 0.18f);
            if (hunger <= 0 || thirst <= 0) health = Mathf.Max(0, health - dt * 1.2f);
            stamina = Mathf.Min(100, stamina + dt * 4f);
            if (health <= 0 && GameManager.Instance != null) GameManager.Instance.GameOver();
        }
        public void Damage(float amount) => health = Mathf.Max(0, health - amount);
        public void Eat(float amount) { hunger = Mathf.Min(100, hunger + amount); }
        public void Drink(float amount) { thirst = Mathf.Min(100, thirst + amount); }
    }
}
