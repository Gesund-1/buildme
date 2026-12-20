using System.Collections.Generic;
using UnityEngine;

namespace LastShelter
{
    public class WorldBuilder : MonoBehaviour
    {
        public static WorldBuilder Instance { get; private set; }
        readonly List<GameObject> pickups = new List<GameObject>();
        Sprite pixel;
        void Awake() { Instance = this; }
        void Start()
        {
            pixel = MakeSprite(new Color(0.22f, 0.38f, 0.24f));
            BuildGround();
            BuildPlayer();
            BuildPickups();
            BuildZombies();
            BuildShelter();
        }

        Sprite MakeSprite(Color c)
        {
            Texture2D t = new Texture2D(16, 16, TextureFormat.RGBA32, false);
            Color[] p = new Color[256]; for (int i = 0; i < p.Length; i++) p[i] = c;
            t.SetPixels(p); t.filterMode = FilterMode.Point; t.Apply();
            return Sprite.Create(t, new Rect(0,0,16,16), new Vector2(.5f,.5f), 16);
        }
        GameObject Block(string name, Vector2 pos, Color color, Vector2 scale, bool collider = false)
        {
            var go = new GameObject(name); go.transform.position = pos; go.transform.localScale = scale;
            var sr = go.AddComponent<SpriteRenderer>(); sr.sprite = MakeSprite(color);
            if (collider) go.AddComponent<BoxCollider2D>();
            return go;
        }
        void BuildGround()
        {
            Block("Forest Ground", Vector2.zero, new Color(.16f,.25f,.17f), new Vector2(24,16));
            for (int i=0;i<70;i++)
            {
                float x=Random.Range(-11f,11f), y=Random.Range(-7f,7f);
                Block("Grass Detail", new Vector2(x,y), new Color(.22f,.32f,.20f), Vector2.one * Random.Range(.12f,.25f));
            }
            for (int i=0;i<24;i++)
            {
                float x=Random.Range(-10f,10f), y=Random.Range(-6f,6f);
                var tree=Block("Tree",new Vector2(x,y),new Color(.08f,.16f,.09f),new Vector2(.9f,1.2f),true);
                tree.GetComponent<SpriteRenderer>().sortingOrder = 1;
            }
            var cam = Camera.main;
            if (cam != null) { cam.orthographic = true; cam.orthographicSize = 7; cam.transform.position = new Vector3(0,0,-10); cam.backgroundColor = new Color(.08f,.12f,.09f); }
        }
        void BuildPlayer()
        {
            var go=Block("Survivor",Vector2.zero,new Color(.25f,.72f,.88f),new Vector2(.65f,.8f));
            go.tag="Player"; go.AddComponent<Rigidbody2D>(); go.AddComponent<BoxCollider2D>(); go.AddComponent<PlayerController>();
            go.GetComponent<SpriteRenderer>().sortingOrder=5;
        }
        void BuildPickups()
        {
            for(int i=0;i<12;i++)
            {
                string id=i%3==0?"food":(i%3==1?"wood":"stone");
                Color c=id=="food"?new Color(.85f,.35f,.25f):(id=="wood"?new Color(.55f,.32f,.16f):new Color(.55f,.58f,.6f));
                var go=Block("Pickup_"+id,new Vector2(Random.Range(-9f,9f),Random.Range(-5f,5f)),c,Vector2.one*.42f);
                go.AddComponent<Pickup>().itemId=id; pickups.Add(go);
            }
        }
        void BuildZombies()
        {
            for(int i=0;i<5;i++)
            {
                var go=Block("Zombie Walker",new Vector2(Random.Range(-8f,8f),Random.Range(-5f,5f)),new Color(.42f,.68f,.28f),new Vector2(.7f,.8f));
                go.AddComponent<Rigidbody2D>(); go.AddComponent<BoxCollider2D>(); go.AddComponent<ZombieAI>();
                go.GetComponent<SpriteRenderer>().sortingOrder=4;
            }
        }
        void BuildShelter()
        {
            Block("Shelter Floor",new Vector2(8,4),new Color(.38f,.27f,.18f),new Vector2(3,2));
            Block("Campfire",new Vector2(8,4),new Color(.95f,.38f,.08f),Vector2.one*.5f);
        }
        public void CollectNearest(Vector2 pos)
        {
            Pickup nearest=null; float best=1.8f;
            foreach(var p in FindObjectsOfType<Pickup>())
            {
                float d=Vector2.Distance(pos,p.transform.position);
                if(d<best){best=d;nearest=p;}
            }
            if(nearest!=null){GameManager.Instance.Inventory.Add(nearest.itemId,1);Destroy(nearest.gameObject);}
        }
    }
}
