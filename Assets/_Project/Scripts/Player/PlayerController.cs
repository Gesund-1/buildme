using UnityEngine;

namespace LastShelter
{
    [RequireComponent(typeof(Rigidbody2D))]
    public class PlayerController : MonoBehaviour
    {
        public float moveSpeed = 4f;
        Rigidbody2D body;
        Vector2 moveInput;
        float attackCooldown;

        void Awake()
        {
            body = GetComponent<Rigidbody2D>();
            body.gravityScale = 0;
            body.freezeRotation = true;
        }

        void Update()
        {
            if (GameManager.Instance != null && GameManager.Instance.IsGameOver) return;
            moveInput = new Vector2(Input.GetAxisRaw("Horizontal"), Input.GetAxisRaw("Vertical")).normalized;
            if (Input.GetKeyDown(KeyCode.Space)) Attack();
            if (Input.GetKeyDown(KeyCode.E)) WorldBuilder.Instance?.CollectNearest(transform.position);
            if (Input.GetKeyDown(KeyCode.F)) Eat();
            if (Input.GetKeyDown(KeyCode.I)) HUDController.Instance?.ToggleInventory();
            attackCooldown -= Time.deltaTime;
        }

        void FixedUpdate()
        {
            body.velocity = moveInput * moveSpeed;
        }

        public void SetMoveInput(Vector2 input) { moveInput = Vector2.ClampMagnitude(input, 1f); }

        public void Attack()
        {
            if (attackCooldown > 0) return;
            attackCooldown = 0.45f;
            Collider2D[] hits = Physics2D.OverlapCircleAll(transform.position, 1.25f);
            foreach (var hit in hits)
            {
                ZombieAI zombie = hit.GetComponent<ZombieAI>();
                if (zombie != null) zombie.TakeDamage(25);
            }
        }

        public void Eat()
        {
            if (GameManager.Instance == null) return;
            if (GameManager.Instance.Inventory.Remove("food", 1))
                GameManager.Instance.PlayerStats.Eat(35);
        }
    }
}
