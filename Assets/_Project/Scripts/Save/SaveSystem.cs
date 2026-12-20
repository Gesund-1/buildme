using UnityEngine;
namespace LastShelter
{
    [System.Serializable] public class SaveData
    {
        public float health,hunger,thirst,stamina,infection;
        public Inventory inventory;
    }
    public static class SaveSystem
    {
        const string Key="last_shelter_save_v1";
        public static void Save(PlayerStats s, Inventory i)
        {
            var d=new SaveData{health=s.health,hunger=s.hunger,thirst=s.thirst,stamina=s.stamina,infection=s.infection,inventory=i};
            PlayerPrefs.SetString(Key,JsonUtility.ToJson(d)); PlayerPrefs.Save();
        }
        public static void Load(PlayerStats s, Inventory i)
        {
            if(!PlayerPrefs.HasKey(Key)) return;
            try
            {
                var d=JsonUtility.FromJson<SaveData>(PlayerPrefs.GetString(Key));
                if(d==null)return;
                s.health=d.health;s.hunger=d.hunger;s.thirst=d.thirst;s.stamina=d.stamina;s.infection=d.infection;
                if(d.inventory!=null)i.items=d.inventory.items;
            } catch { Debug.LogWarning("Save data could not be loaded; using defaults."); }
        }
    }
}
