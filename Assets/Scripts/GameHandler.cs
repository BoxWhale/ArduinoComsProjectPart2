using System;
using System.Collections.Concurrent;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;
using TMPro;
using UnityEngine;

// UDP JSON packet format from Arduino:
// {"state":0,"win":2,"wrong":0,"time":301,"val":0,"p1":0,"p2":0,"p3":0}

[Serializable]
public class ArduinoData
{
    public int state; // 0 = ACTIVE, 1 = ENDED
    public int win;   // 0 = WON, 1 = LOST, 2 = NOT_CONCLUDED
    public int wrong; // 0 = false, 1 = true
    public int time;
    public int val;   // 0-255 representing the 8 switches
    public int p1;    // 0 = OFF, 1 = ON
    public int p2;    // 0 = OFF, 1 = ON
    public int p3;    // 0 = OFF, 1 = ON

    public bool IsWrong => wrong != 0;

    public int[] ProximityState => new int[] { p1, p2, p3 };

    public int[] SwitchState => new int[]
    {
        (val >> 7) & 1, // A
        (val >> 6) & 1, // B
        (val >> 5) & 1, // C
        (val >> 4) & 1, // D
        (val >> 3) & 1, // E
        (val >> 2) & 1, // F
        (val >> 1) & 1, // G
        val & 1         // H
    };
}

public class GameHandler : MonoBehaviour
{
    public int udpPort = 8888;
    public string arduinoIp = "192.168.4.1";
    public ArduinoData latestData;

    public GameObject[] bitLigts;
    public GameObject[] bitLigtsApprox;
    public GameObject[] bitLightState;
    public TextMeshProUGUI timeDisplay;
    public int timeChange = -1;
    public TextMeshProUGUI gameStateDisplay;
    public GameObject Door;

    public int[] switchState = new int[8] { 0, 0, 0, 0, 0, 0, 0, 0 };
    public int[] proximityState = new int[3] { 0, 0, 0 };

    private UdpClient _client;
    private Thread _thread;
    private volatile bool _running;
    private readonly ConcurrentQueue<string> _queue = new ConcurrentQueue<string>();

    void Start()
    {
        ResetLights();

        if (udpPort < 1 || udpPort > 65535)
        {
            Debug.LogError("UDP listen port must be between 1 and 65535.", this);
            return;
        }

        try
        {
            _client = new UdpClient(udpPort);
            _running = true;
            _thread = new Thread(ReceiveLoop) { IsBackground = true };
            _thread.Start();
        }
        catch (SocketException ex)
        {
            Debug.LogError($"Could not bind UDP port {udpPort}: {ex.Message}", this);
            StopUdpListener();
        }
    }

    private void ReceiveLoop()
    {
        IPEndPoint ep = new IPEndPoint(IPAddress.Any, udpPort);

        while (_running)
        {
            try
            {
                byte[] data = _client.Receive(ref ep);
                if (data.Length > 0)
                {
                    _queue.Enqueue(Encoding.UTF8.GetString(data));
                }
            }
            catch (SocketException)
            {
                // Expected when _client.Close() interrupts Receive()
            }
            catch (ObjectDisposedException)
            {
                // Expected if the socket is disposed mid-call during shutdown
            }
        }
    }

    void Update()
    {
        string newestJson = null;
        while (_queue.TryDequeue(out string msg))
        {
            newestJson = msg;
        }

        if (!string.IsNullOrEmpty(newestJson))
        {
            ProcessPacket(newestJson);
        }

        if (Input.GetKeyDown(KeyCode.Space))
        {
            SendRestartCommand();
        }
    }

    public void SendRestartCommand()
    {
        if (_client == null)
        {
            Debug.LogWarning("UDP client is not initialized; cannot send RESTART.", this);
            return;
        }

        try
        {
            byte[] payload = Encoding.UTF8.GetBytes("RESTART");
            _client.Send(payload, payload.Length, arduinoIp, udpPort);
            Debug.Log($"Sent RESTART command to {arduinoIp}:{udpPort}");
        }
        catch (Exception ex)
        {
            Debug.LogError($"Failed to send RESTART command: {ex.Message}", this);
        }
    }

    private void ProcessPacket(string packet)
    {
        Debug.Log("Processing...");
        ArduinoData arduinoData;
        try
        {
            arduinoData = JsonUtility.FromJson<ArduinoData>(packet);
        }
        catch (ArgumentException ex)
        {
            Debug.LogWarning("UDP JSON parsing failed: " + ex.Message, this);
            return;
        }

        if (!IsValidSnapshot(arduinoData))
        {
            Debug.LogWarning("Ignoring invalid Arduino UDP snapshot: " + packet, this);
            return;
        }

        latestData = arduinoData;

        UpdateGameState(arduinoData.IsWrong ? 2 : arduinoData.state, arduinoData.win);

        if (arduinoData.time != timeChange)
        {
            UpdateTimeDisplay(arduinoData.time);
            timeChange = arduinoData.time;
        }

        int[] switchValues = arduinoData.SwitchState;
        if (!AreStatesEqual(switchState, switchValues))
        {
            for (int i = 0; i < switchValues.Length; i++)
            {
                bitLigts[i].GetComponent<Light>().enabled = switchValues[i] == 1;
            }
            switchState = switchValues;
        }

        int[] proximityValues = arduinoData.ProximityState;
        if (!AreStatesEqual(proximityState, proximityValues))
        {
            for (int i = 0; i < proximityValues.Length; i++)
            {
                bitLigtsApprox[i].GetComponent<Light>().enabled = proximityValues[i] == 1;
            }
            proximityState = proximityValues;
        }
    }

    private bool IsValidSnapshot(ArduinoData data)
    {
        return data != null
            && data.state >= 0 && data.state <= 1
            && data.win >= 0 && data.win <= 2
            && data.wrong >= 0 && data.wrong <= 1
            && data.time >= 0
            && data.val >= 0 && data.val <= 255
            && data.p1 >= 0 && data.p1 <= 1
            && data.p2 >= 0 && data.p2 <= 1
            && data.p3 >= 0 && data.p3 <= 1;
    }

    private void ResetLights()
    {
        foreach (GameObject lightObj in bitLigts)
            lightObj.GetComponent<Light>().enabled = false;

        foreach (GameObject lightObj in bitLigtsApprox)
            lightObj.GetComponent<Light>().enabled = false;

        foreach (GameObject lightObj in bitLightState)
            lightObj.GetComponent<Light>().enabled = false;
    }

    private bool AreStatesEqual(int[] currentState, int[] receivedState)
    {
        if (currentState == null || receivedState == null || currentState.Length != receivedState.Length)
            return false;

        for (int i = 0; i < currentState.Length; i++)
        {
            if (currentState[i] != receivedState[i])
                return false;
        }

        return true;
    }

    private void UpdateGameState(int gameState, int winState)
    {
        if (winState != 2)
        {
            UpdateWinState(winState);
            return;
        }

        if (gameState == 0)
            gameStateDisplay.text = "Waiting for responds";
        else if (gameState == 1)
            gameStateDisplay.text = "Game Ended";
        else if (gameState == 2)
            gameStateDisplay.text = "Wrong!";
    }

    private void UpdateWinState(int winState)
    {
        if (winState == 0)
        {
            Debug.Log("Win State: WON");
            bitLightState[0].GetComponent<Light>().enabled = true;
            bitLightState[1].GetComponent<Light>().enabled = false;
            gameStateDisplay.text = "YOU WIN!";
            Door.SetActive(false);
        }
        else if (winState == 1)
        {
            Debug.Log("Win State: LOST");
            bitLightState[0].GetComponent<Light>().enabled = false;
            bitLightState[1].GetComponent<Light>().enabled = true;
            gameStateDisplay.text = "YOU LOSE!";
        }
        else if (winState == 2)
        {
            Debug.Log("Win State: NOT_CONCLUDED");
            bitLightState[0].GetComponent<Light>().enabled = false;
            bitLightState[1].GetComponent<Light>().enabled = false;
        }
    }

    private void UpdateTimeDisplay(int time)
    {
        timeDisplay.text = "Time:\n" + time + "s";
    }

    private void OnDestroy()
    {
        StopUdpListener();
    }

    private void OnApplicationQuit()
    {
        StopUdpListener();
    }

    private void StopUdpListener()
    {
        _running = false;

        if (_client != null)
        {
            _client.Close();
            _client = null;
        }

        if (_thread != null)
        {
            _thread.Join(200);
            _thread = null;
        }
    }
}