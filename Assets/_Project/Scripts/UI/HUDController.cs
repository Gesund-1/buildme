using UnityEngine;
using UnityEngine.UI;
using UnityEngine.EventSystems;

namespace LastShelter
{
    public class HUDController : MonoBehaviour
    {
        public static HUDController Instance {get;private set;}
        Text status, inventoryText;
        GameObject inventoryPanel;
        PlayerController player;
        Vector2 joystickStart;
        bool joystickHeld;
        void Awake(){Instance=this;}
        void Start()
        {
            player=FindObjectOfType<PlayerController>();
            if(FindObjectOfType<EventSystem>()==null)new GameObject("EventSystem",typeof(EventSystem),typeof(StandaloneInputModule));
            Canvas canvas=new GameObject("Canvas",typeof(Canvas),typeof(CanvasScaler),typeof(GraphicRaycaster)).GetComponent<Canvas>();
            canvas.renderMode=RenderMode.ScreenSpaceOverlay;
            var scaler=canvas.GetComponent<CanvasScaler>();scaler.uiScaleMode=CanvasScaler.ScaleMode.ScaleWithScreenSize;scaler.referenceResolution=new Vector2(1280,720);
            status=Label(canvas.transform,"STATUS",new Vector2(18,-18),new Vector2(330,90),18,TextAnchor.UpperLeft);
            Button(canvas.transform,"ATTACK",new Vector2(-100,100),new Vector2(120,62),()=>player?.Attack());
            Button(canvas.transform,"PICKUP",new Vector2(-245,100),new Vector2(120,62),()=>WorldBuilder.Instance?.CollectNearest(player.transform.position));
            Button(canvas.transform,"EAT",new Vector2(-100,25),new Vector2(120,55),()=>player?.Eat());
            Button(canvas.transform,"BAG",new Vector2(-245,25),new Vector2(120,55),ToggleInventory);
            inventoryPanel=new GameObject("InventoryPanel",typeof(RectTransform),typeof(Image));inventoryPanel.transform.SetParent(canvas.transform,false);
            var rt=inventoryPanel.GetComponent<RectTransform>();rt.anchorMin=new Vector2(.5f,.5f);rt.anchorMax=new Vector2(.5f,.5f);rt.sizeDelta=new Vector2(360,260);
            inventoryPanel.GetComponent<Image>().color=new Color(.05f,.07f,.06f,.94f);
            inventoryText=Label(inventoryPanel.transform,"INVENTORY",new Vector2(12,-12),new Vector2(330,230),20,TextAnchor.UpperLeft);
            inventoryPanel.SetActive(false);
        }
        Text Label(Transform parent,string value,Vector2 pos,Vector2 size,int font,TextAnchor anchor)
        {
            var go=new GameObject("Text",typeof(RectTransform),typeof(Text));go.transform.SetParent(parent,false);
            var rt=go.GetComponent<RectTransform>();rt.anchorMin=new Vector2(0,1);rt.anchorMax=new Vector2(0,1);rt.pivot=new Vector2(0,1);rt.anchoredPosition=pos;rt.sizeDelta=size;
            var t=go.GetComponent<Text>();t.text=value;t.font=Resources.GetBuiltinResource<Font>("Arial.ttf");t.fontSize=font;t.color=Color.white;t.alignment=anchor;return t;
        }
        void Button(Transform parent,string title,Vector2 offset,Vector2 size,UnityEngine.Events.UnityAction action)
        {
            var go=new GameObject(title,typeof(RectTransform),typeof(Image),typeof(Button));go.transform.SetParent(parent,false);
            var rt=go.GetComponent<RectTransform>();rt.anchorMin=new Vector2(1,0);rt.anchorMax=new Vector2(1,0);rt.pivot=new Vector2(1,0);rt.anchoredPosition=offset;rt.sizeDelta=size;
            go.GetComponent<Image>().color=new Color(.12f,.2f,.16f,.95f);go.GetComponent<Button>().onClick.AddListener(action);
            var t=Label(go.transform,title,new Vector2(0,0),size,17,TextAnchor.MiddleCenter);t.rectTransform.anchorMin=Vector2.zero;t.rectTransform.anchorMax=Vector2.one;t.rectTransform.offsetMin=Vector2.zero;t.rectTransform.offsetMax=Vector2.zero;
        }
        void Update()
        {
            if(GameManager.Instance==null)return;
            var s=GameManager.Instance.PlayerStats;s.Tick(Time.deltaTime);
            status.text=$"LAST SHELTER  |  DAY 01\nHP {s.health:0}   HUNGER {s.hunger:0}\nTHIRST {s.thirst:0}   STAMINA {s.stamina:0}\nWASD/ARROWS move  •  SPACE attack  •  E pickup";
            if(inventoryPanel.activeSelf)inventoryText.text="INVENTORY\n\n"+GameManager.Instance.Inventory.Summary();
            if(Input.GetKeyDown(KeyCode.F5))SaveSystem.Save(s,GameManager.Instance.Inventory);
        }
        public void ToggleInventory(){if(inventoryPanel!=null)inventoryPanel.SetActive(!inventoryPanel.activeSelf);}
        void OnApplicationPause(bool pause){if(pause&&GameManager.Instance!=null)SaveSystem.Save(GameManager.Instance.PlayerStats,GameManager.Instance.Inventory);}
        void OnApplicationQuit(){if(GameManager.Instance!=null)SaveSystem.Save(GameManager.Instance.PlayerStats,GameManager.Instance.Inventory);}
    }
}
