using UnityEngine;

namespace LastShelter
{
    [RequireComponent(typeof(Rigidbody2D))]
    public class ZombieAI : MonoBehaviour
    {
        public float health = 50;
        public float speed = 1.45f;
        public float damage = 8;
        Rigidbody2D body;
        Transform player;
        float attackTimer;

        void Awake() { body = GetComponent<Rigidbody2D>(); body.gravityScale = 0; body.freezeRotation = true; }
        void Start()
        {
            var p = GameObject.FindGameObjectWithTag("Player");
            if (p != null) player = p.transform;
        }
        void FixedUpdate()
        {
            if (player == null || (GameManager.Instance != null && GameManager.Instance.IsGameOver)) return;
            Vector2 delta = (Vector2)(player.position - transform.position);
            if (delta.magnitude > 0.85f && delta.magnitude < 8f)
                body.velocity = delta.normalized * speed;
            else body.velocity = Vector2.zero;
            if (delta.magnitude <= 0.9f)
            {
                attackTimer -= Time.fixedDeltaTime;
                if (attackTimer <= 0)
                {
                    attackTimer = 1.3f;
                    GameManager.Instance?.PlayerStats.Damage(damage);
                }
            }
        }
        public void TakeDamage(float value)
        {
            health -= value;
            if (health <= 0)
            {
                GameManager.Instance?.Inventory.Add("scrap", 1);
                Destroy(gameObject);
            }
        }
    }
}
